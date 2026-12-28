#include "Export/ExportGatherer.h"

#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include "Export/ExportComposedMedia.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportPathRules.h"
#include "Export/RomArtifacts.h"
#include "Import/ImportMediaKinds.h"
#include "Path.h"
#include "Sources/MemFileTree.h"
#include "Sources/SharePath.h"
#include "UniqueId.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxMediaProblemsPerSystem = 10;

// The gathering of one system.
class SystemGatherer
{
public:
    SystemGatherer(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const ExportSystemSnapshot& system, ExportWanted& wanted, ExportSystemWanted& output,
                   const std::atomic<bool>* cancel)
        : m_snapshot(snapshot), m_sources(sources), m_system(system), m_wanted(wanted), m_output(output), m_cancel(cancel)
    {
        for (std::size_t i = 0; i < snapshot.sources.size(); ++i)
        {
            if (snapshot.sources[i].useForRoms)
                m_romSources.push_back(i);
            if (snapshot.sources[i].useForMetaData)
                m_metaSources.push_back(i);
        }
    }

    void Run()
    {
        m_output.folderName = m_system.folderName;
        m_output.games.resize(m_system.games.size());
        for (std::size_t i = 0; i < m_system.games.size(); ++i)
        {
            if (m_cancel != nullptr && m_cancel->load())
                return;
            GatherGame(m_system.games[i], m_output.games[i]);
        }
        GatherTextFiles();
        if (m_vanished > MaxMediaProblemsPerSystem)
        {
            AddProblem(ExportProblemKind::MissingInSource, {}, std::format("{} more published media file(s) are gone", m_vanished - MaxMediaProblemsPerSystem));
        }
        if (m_missingMedia > MaxMediaProblemsPerSystem)
        {
            AddProblem(ExportProblemKind::MissingInSource, {},
                       std::format("{} more media file(s) that games name are not in any source", m_missingMedia - MaxMediaProblemsPerSystem));
        }
    }

private:
    // The system's folder in a source, listed once; null when the source has no such folder or cannot be read.
    const MemFileTree* TreeOf(std::size_t sourceIndex)
    {
        const auto found = m_trees.find(sourceIndex);
        if (found != m_trees.end())
            return found->second.get();
        std::unique_ptr<MemFileTree> tree;
        const std::shared_ptr<const FileSource> source = m_sources.Get(sourceIndex);
        if (!source)
        {
            if (m_failedSources.insert(sourceIndex).second && !m_reportedSources.contains(sourceIndex))
                ReportSourceFailure(sourceIndex, m_sources.Problem(sourceIndex));
        }
        else
        {
            const std::string directory = source->SystemDirectory(m_system.folderName);
            const std::expected<FileEntry, GenericData::Error> entry = source->Stat(directory);
            if (!entry)
            {
                ReportSourceFailure(sourceIndex, entry.error().ToString());
            }
            else if (entry->kind == FileKind::Directory)
            {
                std::expected<MemFileTree, GenericData::Error> built = MemFileTree::Build(*source, directory, -1, m_cancel);
                if (built)
                    tree = std::make_unique<MemFileTree>(std::move(*built));
                else if (m_cancel == nullptr || !m_cancel->load())
                    ReportSourceFailure(sourceIndex, built.error().ToString());
            }
        }
        const MemFileTree* result = tree.get();
        m_trees.emplace(sourceIndex, std::move(tree));
        return result;
    }

    void ReportSourceFailure(std::size_t sourceIndex, const std::string& reason)
    {
        m_wanted.sourceFailure = true;
        m_reportedSources.insert(sourceIndex);
        AddProblem(ExportProblemKind::SourceUnavailable, {}, std::format("the source '{}' cannot be read for {}: {}", m_snapshot.sources[sourceIndex].name, m_system.folderName, reason));
    }

    void AddProblem(ExportProblemKind kind, std::string path, std::string message)
    {
        ExportProblem problem;
        problem.kind = kind;
        problem.system = m_system.folderName;
        problem.path = std::move(path);
        problem.message = std::move(message);
        m_wanted.problems.push_back(std::move(problem));
    }

    std::size_t IndexOfSource(const GenericData::UniqueId& id) const
    {
        if (id.IsNull())
            return ExportWantedFile::NoSource;
        for (std::size_t i = 0; i < m_snapshot.sources.size(); ++i)
        {
            if (m_snapshot.sources[i].id == id)
                return i;
        }
        return ExportWantedFile::NoSource;
    }

    // The sources to try for a thing: the one recorded for it first, then `candidates`.
    std::vector<std::size_t> Order(std::size_t preferred, const std::vector<std::size_t>& candidates) const
    {
        std::vector<std::size_t> order;
        if (preferred != ExportWantedFile::NoSource)
            order.push_back(preferred);
        for (const std::size_t index : candidates)
        {
            if (index != preferred)
                order.push_back(index);
        }
        return order;
    }

    ExportWantedFile MakeFile(std::size_t sourceIndex, const MemFileTree& tree, const std::string& relative, const MemFileNode& node, ExportFileRole role, const std::string& game = {}) const
    {
        ExportWantedFile file;
        file.path = ExportPathRules::Join("roms/" + m_system.folderName, relative);
        file.role = role;
        file.system = m_system.folderName;
        file.game = game;
        file.sourceIndex = sourceIndex;
        file.origin.sourceName = m_snapshot.sources[sourceIndex].name;
        file.origin.sourceId = m_snapshot.sources[sourceIndex].id.ToString();
        file.origin.sharePath = SharePath::Join(tree.RootPath(), relative);
        file.origin.size = node.entry.size;
        file.origin.time = node.entry.modifiedTime;
        return file;
    }

    // Adds a file, or all files below a folder; the role is Rom for what is at or below the primary path.
    void AddArtifact(std::size_t sourceIndex, const MemFileTree& tree, const RomArtifactSet& set, const RomArtifact& artifact, const std::string& game)
    {
        const MemFileNode* node = tree.Find(SharePath::Join(tree.RootPath(), artifact.path));
        if (node == nullptr)
            return;
        AddNode(sourceIndex, tree, set, artifact.path, *node, game);
    }

    void AddNode(std::size_t sourceIndex, const MemFileTree& tree, const RomArtifactSet& set, const std::string& relative, const MemFileNode& node, const std::string& game)
    {
        if (node.entry.kind == FileKind::File)
        {
            const bool isRom = relative == set.primaryPath || relative.starts_with(set.primaryPath + "/");
            AddWanted(MakeFile(sourceIndex, tree, relative, node, isRom ? ExportFileRole::Rom : ExportFileRole::Artifact, game));
        }
        else if (node.entry.kind == FileKind::Directory && !node.entry.isSymlink)
        {
            for (const auto& child : node.children)
                AddNode(sourceIndex, tree, set, ExportPathRules::Join(relative, child->entry.name), *child, game);
        }
    }

    void AddWanted(ExportWantedFile file)
    {
        const std::optional<std::string> clean = ExportPathRules::CleanRelative(file.path);
        if (!clean || *clean != file.path)
        {
            AddProblem(ExportProblemKind::InvalidPath, file.path, "the name cannot be stored at the destination (a character a file name may not have, or it leaves the folder); left out");
            return;
        }
        m_output.files.push_back(std::move(file));
    }

    RomArtifactSet FindRom(const ExportGameSnapshot& game, std::size_t& foundSource, std::string& romPath)
    {
        const std::string& recorded = game.values.romPath;
        for (const std::size_t sourceIndex : Order(IndexOfSource(game.values.sourceForRom), m_romSources))
        {
            const MemFileTree* tree = TreeOf(sourceIndex);
            if (tree == nullptr)
                continue;
            RomArtifactSet set = RomArtifacts::Collect(m_system.folderName, recorded, *m_sources.Get(sourceIndex), *tree);
            if (set.found)
            {
                foundSource = sourceIndex;
                romPath = recorded;
                return set;
            }
        }
        // The recorded name may be of an older container format ("Game.pbp", now "Game.chd").
        const std::string clean = RomArtifacts::CleanGameListPath(recorded);
        if (!clean.empty())
        {
            for (const std::size_t sourceIndex : Order(IndexOfSource(game.values.sourceForRom), m_romSources))
            {
                const MemFileTree* tree = TreeOf(sourceIndex);
                if (tree == nullptr)
                    continue;
                const std::shared_ptr<const FileSource> source = m_sources.Get(sourceIndex);
                const std::string share = source->FindFileByBaseName(m_system.folderName, clean);
                if (share.empty())
                    continue;
                const std::optional<std::string> relative = ExportPathRules::RelativeTo(share, tree->RootPath());
                if (!relative)
                    continue;
                RomArtifactSet set = RomArtifacts::Collect(m_system.folderName, *relative, *source, *tree);
                if (set.found)
                {
                    foundSource = sourceIndex;
                    romPath = "./" + *relative;
                    return set;
                }
            }
        }
        return {};
    }

    void GatherGame(const ExportGameSnapshot& game, ExportGameWanted& output)
    {
        std::size_t romSource = ExportWantedFile::NoSource;
        std::string romPath;
        const RomArtifactSet set = FindRom(game, romSource, romPath);
        if (set.found)
        {
            output.romFound = true;
            output.romPath = romPath;
            const MemFileTree* tree = TreeOf(romSource);
            for (const RomArtifact& artifact : set.artifacts)
                AddArtifact(romSource, *tree, set, artifact, game.values.name);
            for (const std::string& note : set.notes)
                AddProblem(ExportProblemKind::MissingInSource, {}, note);
        }
        else
        {
            output.romPath = game.values.romPath;
            AddProblem(ExportProblemKind::MissingInSource, game.values.romPath, std::format("the ROM of '{}' is not in any source", game.values.name));
        }

        // What the game publishes comes first and replaces the source's medium of the same tag.
        std::set<std::string> published;
        for (const ExportPublishedMedia& media : game.published)
        {
            if (GatherPublished(game, media, output))
                published.insert(media.tag);
        }
        for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        {
            if (!game.values.media[i].empty() && !published.contains(std::string(ImportMediaKinds::Tag(i))))
                GatherMedia(game, std::string(ImportMediaKinds::Tag(i)), game.values.media[i], IndexOfSource(game.values.sourceForMedia[i]), output);
        }
        for (const auto& [tag, path] : game.values.customMedia)
        {
            if (!path.empty() && !published.contains(tag))
                GatherMedia(game, tag, path, ExportWantedFile::NoSource, output);
        }
    }

    // A file the game publishes: it is looked at here, on the worker (its size and time are those the plan compares). False when it is not there
    // any more (the source's medium for the tag then stays).
    bool GatherPublished(const ExportGameSnapshot& game, const ExportPublishedMedia& media, ExportGameWanted& output)
    {
        if (media.kind == ExportOriginKind::Composed)
            return GatherComposed(game, media, output);
        const std::filesystem::path native = GenericData::Path::FromUtf8(media.file);
        std::error_code ec;
        const std::filesystem::file_status status = std::filesystem::status(native, ec);
        const std::uint64_t size = ec || status.type() != std::filesystem::file_type::regular ? 0 : std::filesystem::file_size(native, ec);
        const std::optional<std::int64_t> time = ExportFileTimes::Of(native);
        if (ec || status.type() != std::filesystem::file_type::regular || !time)
        {
            if (++m_vanished <= MaxMediaProblemsPerSystem)
                AddProblem(ExportProblemKind::MissingInSource, {}, std::format("the {} file of '{}' ({}) is gone; not published", media.tag, game.values.name, media.identity));
            return false;
        }
        const std::string relative = "media/" + media.tag + "/" + game.mediaName + GenericData::Path::ToNativeUtf8(native.extension());
        ExportWantedFile file;
        file.path = ExportPathRules::Join("roms/" + m_system.folderName, relative);
        file.role = ExportFileRole::Media;
        file.system = m_system.folderName;
        file.game = game.values.name;
        file.origin.kind = media.kind;
        file.origin.identity = media.identity;
        file.origin.localFile = media.file;
        file.origin.sourceName = media.kind == ExportOriginKind::CacheFile ? "scrape cache" : "local file";
        file.origin.size = size;
        file.origin.time = *time;
        output.media.emplace_back(media.tag, "./" + relative);
        AddWanted(std::move(file));
        return true;
    }

    // The picture of a mix: nothing to look at (it is composed at the copy); its size is the estimate and its identity the tag of its plan.
    bool GatherComposed(const ExportGameSnapshot& game, const ExportPublishedMedia& media, ExportGameWanted& output)
    {
        if (media.plan == nullptr)
            return false;
        const std::string relative = "media/" + media.tag + "/" + game.mediaName + ".png";
        ExportWantedFile file;
        file.path = ExportPathRules::Join("roms/" + m_system.folderName, relative);
        file.role = ExportFileRole::Media;
        file.system = m_system.folderName;
        file.game = game.values.name;
        file.origin.kind = ExportOriginKind::Composed;
        file.origin.identity = media.identity;
        file.origin.sourceName = "mix";
        file.origin.size = ExportComposedMedia::EstimateBytes(*media.plan);
        file.plan = media.plan;
        file.sizeEstimated = true;
        output.media.emplace_back(media.tag, "./" + relative);
        AddWanted(std::move(file));
        return true;
    }

    void GatherMedia(const ExportGameSnapshot& game, const std::string& tag, const std::string& path, std::size_t preferred, ExportGameWanted& output)
    {
        const std::string relative = RomArtifacts::CleanGameListPath(path);
        if (relative.empty())
        {
            AddProblem(ExportProblemKind::InvalidPath, path, std::format("the {} path of '{}' is not a path inside the system's folder; left out", tag, game.values.name));
            return;
        }
        for (const std::size_t sourceIndex : Order(preferred, m_metaSources))
        {
            const MemFileTree* tree = TreeOf(sourceIndex);
            if (tree == nullptr)
                continue;
            const MemFileNode* node = tree->Find(SharePath::Join(tree->RootPath(), relative));
            if (node == nullptr || node->entry.kind != FileKind::File)
                continue;
            output.media.emplace_back(tag, "./" + relative);
            AddWanted(MakeFile(sourceIndex, *tree, relative, *node, ExportFileRole::Media, game.values.name));
            return;
        }
        if (++m_missingMedia <= MaxMediaProblemsPerSystem)
            AddProblem(ExportProblemKind::MissingInSource, relative, std::format("the {} of '{}' is not in any source", tag, game.values.name));
    }

    // The text files at the root of the system's folder (first source wins per name).
    void GatherTextFiles()
    {
        std::set<std::string> seen;
        for (const std::size_t sourceIndex : m_romSources)
        {
            const MemFileTree* tree = TreeOf(sourceIndex);
            if (tree == nullptr)
                continue;
            for (const MemFileNode* node : tree->Children(tree->RootPath()))
            {
                const std::string& name = node->entry.name;
                if (node->entry.kind != FileKind::File || name.size() < 5 || ExportPathRules::CaseKey(name).substr(name.size() - 4) != ".txt")
                    continue;
                if (!seen.insert(name).second)
                    continue;
                AddWanted(MakeFile(sourceIndex, *tree, name, *node, ExportFileRole::Text));
            }
        }
    }

    const ExportSnapshot& m_snapshot;
    const ImportSourceSet& m_sources;
    const ExportSystemSnapshot& m_system;
    ExportWanted& m_wanted;
    ExportSystemWanted& m_output;
    const std::atomic<bool>* m_cancel;
    std::vector<std::size_t> m_romSources;
    std::vector<std::size_t> m_metaSources;
    std::map<std::size_t, std::unique_ptr<MemFileTree>> m_trees;
    std::set<std::size_t> m_failedSources;
    std::set<std::size_t> m_reportedSources;
    std::size_t m_missingMedia = 0;
    std::size_t m_vanished = 0;
};

} // namespace

ExportWanted ExportGatherer::Gather(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel)
{
    ExportWanted wanted;
    wanted.systems.resize(snapshot.systems.size());
    for (std::size_t i = 0; i < snapshot.systems.size(); ++i)
    {
        if (cancel != nullptr && cancel->load())
            break;
        SystemGatherer(snapshot, sources, snapshot.systems[i], wanted, wanted.systems[i], cancel).Run();
    }
    return wanted;
}

} // namespace RetroManager
