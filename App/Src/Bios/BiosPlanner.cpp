#include "Bios/BiosPlanner.h"

#include <format>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "Bios/BiosListReader.h"
#include "Bios/MameDependencyReader.h"
#include "Export/ExportPathRules.h"
#include "Sources/SharePath.h"
#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

namespace
{

constexpr int MaxIndexDepth = 12;

bool IsSkippedFolder(const std::string& name)
{
    static const char* const skipped[] = {"media", "images", "videos", "manuals", "downloaded_images", "downloaded_videos", "snap", "wheel", "marquee"};
    const std::string key = BiosHeadingMatch::Key(name);
    for (const char* skip : skipped)
    {
        if (key == skip)
            return true;
    }
    return false;
}

bool EndsWith(const std::string& text, const char* suffix)
{
    return BiosHeadingMatch::Key(text).ends_with(suffix);
}

// The zip and 7z files and the folders below one system folder of one source, by lower case name.
struct SetIndex
{
    struct Item
    {
        std::string path;
        FileEntry entry;
    };
    std::unordered_map<std::string, Item> files;
    std::unordered_map<std::string, Item> dirs;
};

// Where one dependency set was found.
struct SetLocation
{
    bool searched = false;
    bool haveFile = false;
    std::size_t fileSource = 0;
    std::string filePath;
    FileEntry fileEntry;
    std::string extension;
    bool haveDir = false;
    std::size_t dirSource = 0;
    std::string dirPath;
};

class Planner
{
public:
    Planner(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel) : m_snapshot(snapshot), m_sources(sources), m_cancel(cancel)
    {
        for (std::size_t i = 0; i < snapshot.sources.size(); ++i)
        {
            if (snapshot.sources[i].useForBios)
                m_biosSources.push_back(i);
        }
        m_arcadeSources = m_biosSources;
        for (std::size_t i = 0; i < snapshot.sources.size(); ++i)
        {
            if (snapshot.sources[i].useForRoms && !snapshot.sources[i].useForBios)
                m_arcadeSources.push_back(i);
        }
    }

    BiosPlan Run()
    {
        PlanConsole();
        PlanArcade();
        return std::move(m_plan);
    }

private:
    bool Cancelled() const { return m_cancel != nullptr && m_cancel->load(); }

    void Note(ExportProblemKind kind, std::string system, std::string path, std::string message)
    {
        ExportProblem problem;
        problem.kind = kind;
        problem.system = std::move(system);
        problem.path = std::move(path);
        problem.message = std::move(message);
        m_plan.problems.push_back(std::move(problem));
    }

    void SourceFailed(std::size_t index, const std::string& why)
    {
        m_plan.sourceFailure = true;
        Note(ExportProblemKind::SourceUnavailable, {}, {}, std::format("the source '{}' cannot be read for BIOS files: {}", m_snapshot.sources[index].name, why));
    }

    // Adds a wanted file (once per destination path).
    bool AddWanted(const std::string& destination, std::size_t sourceIndex, const std::string& sharePath, const FileEntry& entry)
    {
        const std::optional<std::string> clean = ExportPathRules::CleanRelative(destination);
        if (!clean || *clean != destination)
            return false;
        if (!m_added.insert(destination).second)
            return true;
        ExportWantedFile file;
        file.path = destination;
        file.role = ExportFileRole::Bios;
        file.sourceIndex = sourceIndex;
        file.origin.sourceName = m_snapshot.sources[sourceIndex].name;
        file.origin.sourceId = m_snapshot.sources[sourceIndex].id.ToString();
        file.origin.sharePath = sharePath;
        file.origin.size = entry.size;
        file.origin.time = entry.modifiedTime;
        m_plan.files.push_back(std::move(file));
        return true;
    }

    // ---- console BIOS ----

    void PlanConsole()
    {
        if (m_snapshot.systems.empty())
            return;
        if (m_biosSources.empty())
        {
            Note(ExportProblemKind::Note, {}, {}, "no source is marked for BIOS files (UseForBios), so no BIOS list was read; console BIOS files were not exported");
            return;
        }
        BiosList list;
        bool found = false;
        for (const std::size_t index : m_biosSources)
        {
            if (Cancelled())
                return;
            const std::shared_ptr<const FileSource> source = m_sources.Get(index);
            if (!source)
            {
                SourceFailed(index, m_sources.Problem(index));
                continue;
            }
            const std::expected<std::optional<BiosList>, GenericData::Error> read = BiosListReader::ReadFrom(*source);
            if (!read)
            {
                SourceFailed(index, read.error().ToString());
                continue;
            }
            if (!read->has_value())
                continue;
            found = true;
            list.MergeFrom(**read);
        }
        if (!found)
        {
            Note(ExportProblemKind::Note, {}, {}, "no BIOS list found in the sources marked for BIOS; console BIOS files were not exported");
            return;
        }
        if (!list.notes.empty())
            Note(ExportProblemKind::Note, {}, "bios/readme.txt", std::format("{} line(s) of the BIOS list were not understood and were skipped (first: {})", list.notes.size(), list.notes.front()));

        std::vector<std::string> withoutEntry;
        std::set<std::string> listed;
        std::set<std::string> hashed;
        std::vector<std::string> missing;
        std::size_t missingCount = 0;
        for (const ExportSystemSnapshot& system : m_snapshot.systems)
        {
            if (system.info.usesMameDeps)
                continue;
            bool any = false;
            const std::string tableKey = BiosHeadingMatch::Key(system.tableId);
            const std::string folderKey = BiosHeadingMatch::Key(system.folderName);
            for (const BiosListSystem& entry : list.systems)
            {
                const std::string key = BiosHeadingMatch::Key(entry.heading);
                if (!(BiosHeadingMatch::Matches(system.info, key) || key == tableKey || key == folderKey))
                    continue;
                any = true;
                for (const BiosListFile& file : entry.files)
                {
                    if (Cancelled())
                        return;
                    const std::optional<std::string> clean = ExportPathRules::CleanRelative(file.path);
                    if (!clean || !clean->starts_with("bios/"))
                    {
                        if (!m_notedOutside)
                        {
                            m_notedOutside = true;
                            Note(ExportProblemKind::Note, {}, file.path, "a BIOS list entry outside bios/ is ignored (this is the first; others are not listed)");
                        }
                        continue;
                    }
                    if (!listed.insert(*clean).second)
                        continue;
                    if (!file.md5.empty())
                        hashed.insert(file.path);
                    ++m_plan.consoleListed;
                    if (FindConsoleFile(file.path))
                        ++m_plan.consoleFound;
                    else
                    {
                        ++m_plan.consoleMissing;
                        ++missingCount;
                        if (missing.size() < BiosPlanner::MaxListedMissing)
                            missing.push_back(std::format("{} ({})", file.path, system.folderName));
                    }
                }
            }
            if (!any)
                withoutEntry.push_back(system.folderName);
        }
        m_plan.listedWithHashes = hashed.size();
        if (!hashed.empty())
            Note(ExportProblemKind::Note, {}, {}, std::format("the BIOS list gives MD5 values for {} of the files it names for these systems; they are not checked (files are found by name)", hashed.size()));
        for (const std::string& line : missing)
            Note(ExportProblemKind::MissingInSource, {}, {}, "BIOS file not in any source: " + line);
        if (missingCount > missing.size())
            Note(ExportProblemKind::MissingInSource, {}, {}, std::format("{} more BIOS file(s) the list names are not in any source", missingCount - missing.size()));
        if (!withoutEntry.empty())
        {
            std::string names;
            for (const std::string& name : withoutEntry)
                names += (names.empty() ? "" : ", ") + name;
            Note(ExportProblemKind::Note, {}, {}, std::format("no BIOS list entry for {} system(s): {}", withoutEntry.size(), names));
        }
    }

    // The first UseForBios source that has the file (a path relative to the share); wanted at the same path. False when none has it.
    bool FindConsoleFile(const std::string& listed)
    {
        const std::optional<std::string> clean = ExportPathRules::CleanRelative(listed);
        if (!clean)
            return false;
        const std::string sharePath = "/" + *clean;
        for (const std::size_t index : m_biosSources)
        {
            const std::shared_ptr<const FileSource> source = m_sources.Get(index);
            if (!source)
                continue;
            const std::expected<FileEntry, GenericData::Error> entry = source->Stat(sharePath);
            if (!entry || entry->kind != FileKind::File)
                continue;
            AddWanted(*clean, index, sharePath, *entry);
            return true;
        }
        return false;
    }

    // ---- arcade dependency sets ----

    static std::string MachineOf(const std::string& romPath)
    {
        std::string path = romPath;
        for (char& c : path)
        {
            if (c == '\\')
                c = '/';
        }
        const std::size_t slash = path.find_last_of('/');
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        const std::size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot != 0)
            name.resize(dot);
        return BiosHeadingMatch::Key(name);
    }

    void PlanArcade()
    {
        std::vector<const ExportSystemSnapshot*> arcade;
        for (const ExportSystemSnapshot& system : m_snapshot.systems)
        {
            if (system.info.usesMameDeps)
                arcade.push_back(&system);
        }
        if (arcade.empty())
            return;
        if (m_snapshot.mameListXml.empty())
        {
            Note(ExportProblemKind::Note, {}, {}, "MameListXmlPath is not set in the Games Config, so arcade games are exported without their parent, BIOS and device sets");
            return;
        }
        const std::expected<std::shared_ptr<const MameDependencies>, GenericData::Error> read = MameDependencyReader::ReadCached(m_snapshot.mameListXml, m_cancel);
        if (!read)
        {
            if (!Cancelled())
                Note(ExportProblemKind::Note, {}, {}, std::format("the MAME list '{}' cannot be used ({}), so arcade games are exported without their parent, BIOS and device sets",
                                                                  m_snapshot.mameListXml.generic_string(), read.error().ToString()));
            return;
        }
        m_mame = *read;
        for (const std::string& note : m_mame->notes)
            Note(ExportProblemKind::Note, {}, {}, "MAME list: " + note);

        std::set<std::string> foundSets;
        std::map<std::string, std::string> firstNeed;
        std::set<std::string> allSets;
        for (const ExportSystemSnapshot* system : arcade)
        {
            const bool mame = system->tableId == "mame";
            const std::string target = mame ? "bios/mame" : "bios/fbneo";
            for (const ExportGameSnapshot& game : system->games)
            {
                if (Cancelled())
                    return;
                const std::string machine = MachineOf(game.values.romPath);
                if (machine.empty())
                    continue;
                for (const std::string& set : m_mame->Closure(machine, mame))
                {
                    const std::string key = target + "/" + set;
                    allSets.insert(key);
                    if (Locate(system->folderName, set, target).haveFile)
                        foundSets.insert(key);
                    else
                        firstNeed.emplace(key, std::format("'{}' ({}) needs the set '{}'", game.values.name, system->folderName, set));
                }
            }
        }
        std::vector<std::string> missingLines;
        std::size_t missingCount = 0;
        for (const auto& [key, line] : firstNeed)
        {
            if (foundSets.contains(key))
                continue;
            ++missingCount;
            if (missingLines.size() < BiosPlanner::MaxListedMissing)
                missingLines.push_back(line);
        }
        m_plan.arcadeSets = allSets.size();
        m_plan.arcadeMissing = missingCount;
        m_plan.arcadeFound = allSets.size() - missingCount;
        for (const std::string& line : missingLines)
            Note(ExportProblemKind::MissingInSource, {}, {}, "arcade dependency set not in any source: " + line);
        if (missingCount > missingLines.size())
            Note(ExportProblemKind::MissingInSource, {}, {}, std::format("{} more arcade dependency set(s) are not in any source", missingCount - missingLines.size()));
    }

    const SetIndex& IndexFor(std::size_t sourceIndex, const std::string& folderName)
    {
        const auto key = std::make_pair(sourceIndex, folderName);
        const auto found = m_indexes.find(key);
        if (found != m_indexes.end())
            return found->second;
        SetIndex index;
        if (const std::shared_ptr<const FileSource> source = m_sources.Get(sourceIndex))
            IndexTree(*source, source->SystemDirectory(folderName), index, 0);
        return m_indexes.emplace(key, std::move(index)).first->second;
    }

    void IndexTree(const FileSource& source, const std::string& directory, SetIndex& index, int depth)
    {
        if (depth > MaxIndexDepth || Cancelled())
            return;
        const std::expected<std::vector<FileEntry>, GenericData::Error> entries = source.ListDirectory(directory);
        if (!entries)
            return;
        for (const FileEntry& entry : *entries)
        {
            const std::string path = SharePath::Join(directory, entry.name);
            if (entry.kind == FileKind::Directory)
            {
                if (IsSkippedFolder(entry.name))
                    continue;
                index.dirs.emplace(BiosHeadingMatch::Key(entry.name), SetIndex::Item{path, entry});
                IndexTree(source, path, index, depth + 1);
            }
            else if (entry.kind == FileKind::File && (EndsWith(entry.name, ".zip") || EndsWith(entry.name, ".7z")))
            {
                std::string stem = entry.name;
                stem.resize(stem.find_last_of('.'));
                index.files.emplace(BiosHeadingMatch::Key(stem), SetIndex::Item{path, entry});
            }
        }
    }

    // Looks for a dependency set in every source (once per target and set) and wants what it finds.
    const SetLocation& Locate(const std::string& folderName, const std::string& set, const std::string& target)
    {
        SetLocation& location = m_locations[folderName + "|" + target + "/" + set];
        if (location.searched)
            return location;
        location.searched = true;
        for (const std::size_t index : m_arcadeSources)
        {
            const std::shared_ptr<const FileSource> source = m_sources.Get(index);
            if (!source)
                continue;
            for (const std::string& candidate : {"/" + target + "/" + set + ".zip", "/" + target + "/" + set + ".7z", "/bios/" + set + ".zip", "/bios/" + set + ".7z"})
            {
                const std::expected<FileEntry, GenericData::Error> entry = source->Stat(candidate);
                if (entry && entry->kind == FileKind::File)
                {
                    SetFile(location, index, candidate, *entry);
                    break;
                }
            }
            if (!location.haveFile)
            {
                const SetIndex& tree = IndexFor(index, folderName);
                const auto found = tree.files.find(set);
                if (found != tree.files.end())
                    SetFile(location, index, found->second.path, found->second.entry);
            }
            if (location.haveFile)
                break;
        }
        if (location.haveFile)
            AddWanted(target + "/" + set + "." + location.extension, location.fileSource, location.filePath, location.fileEntry);
        if (m_mame->BiosHasDisk(set))
        {
            FindDirectory(location, folderName, set, target);
            if (location.haveDir)
                AddDirectory(location, target + "/" + set);
            else if (m_notedChd.insert(target + "/" + set).second)
                Note(ExportProblemKind::MissingInSource, {}, {}, std::format("the CHD folder of the BIOS set '{}' is not in any source", set));
        }
        return location;
    }

    static void SetFile(SetLocation& location, std::size_t index, const std::string& path, const FileEntry& entry)
    {
        location.haveFile = true;
        location.fileSource = index;
        location.filePath = path;
        location.fileEntry = entry;
        location.extension = EndsWith(path, ".7z") ? "7z" : "zip";
    }

    void FindDirectory(SetLocation& location, const std::string& folderName, const std::string& set, const std::string& target)
    {
        for (const std::size_t index : m_arcadeSources)
        {
            const std::shared_ptr<const FileSource> source = m_sources.Get(index);
            if (!source)
                continue;
            for (const std::string& candidate : {"/" + target + "/" + set, "/bios/" + set})
            {
                if (source->IsDirectory(candidate))
                {
                    location.haveDir = true;
                    location.dirSource = index;
                    location.dirPath = candidate;
                    return;
                }
            }
            const SetIndex& tree = IndexFor(index, folderName);
            const auto found = tree.dirs.find(set);
            if (found != tree.dirs.end())
            {
                location.haveDir = true;
                location.dirSource = index;
                location.dirPath = found->second.path;
                return;
            }
        }
    }

    void AddDirectory(const SetLocation& location, const std::string& destination)
    {
        if (const std::shared_ptr<const FileSource> source = m_sources.Get(location.dirSource))
            AddDirectoryTree(*source, location.dirSource, location.dirPath, destination, 0);
    }

    void AddDirectoryTree(const FileSource& source, std::size_t index, const std::string& directory, const std::string& destination, int depth)
    {
        if (depth > MaxIndexDepth || Cancelled())
            return;
        const std::expected<std::vector<FileEntry>, GenericData::Error> entries = source.ListDirectory(directory);
        if (!entries)
        {
            SourceFailed(index, entries.error().ToString());
            return;
        }
        for (const FileEntry& entry : *entries)
        {
            const std::string path = SharePath::Join(directory, entry.name);
            const std::string target = destination + "/" + entry.name;
            if (entry.kind == FileKind::Directory)
                AddDirectoryTree(source, index, path, target, depth + 1);
            else if (entry.kind == FileKind::File)
                AddWanted(target, index, path, entry);
        }
    }

    const ExportSnapshot& m_snapshot;
    const ImportSourceSet& m_sources;
    const std::atomic<bool>* m_cancel;
    std::vector<std::size_t> m_biosSources;
    std::vector<std::size_t> m_arcadeSources;
    std::shared_ptr<const MameDependencies> m_mame;
    BiosPlan m_plan;
    std::set<std::string> m_added;
    std::set<std::string> m_notedChd;
    std::map<std::pair<std::size_t, std::string>, SetIndex> m_indexes;
    std::unordered_map<std::string, SetLocation> m_locations;
    bool m_notedOutside = false;
};

} // namespace

BiosPlan BiosPlanner::Plan(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel)
{
    return Planner(snapshot, sources, cancel).Run();
}

} // namespace RetroManager
