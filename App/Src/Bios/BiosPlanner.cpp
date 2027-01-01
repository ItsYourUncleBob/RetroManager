#include "Bios/BiosPlanner.h"

#include <format>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "Bios/ArcadeLists.h"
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
constexpr std::size_t MaxNamedFiles = 2;
constexpr std::size_t MaxNamedSets = 3;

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
    bool AddWanted(const std::string& destination, std::size_t sourceIndex, const std::string& sharePath, const FileEntry& entry, const std::string& system, const std::string& game)
    {
        const std::optional<std::string> clean = ExportPathRules::CleanRelative(destination);
        if (!clean || *clean != destination)
            return false;
        if (!m_added.insert(destination).second)
            return true;
        ExportWantedFile file;
        file.path = destination;
        file.role = ExportFileRole::Bios;
        file.system = system;
        file.game = game;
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
        // Only systems that are not arcade ones use the lists; with none nothing is said.
        bool anyConsole = false;
        for (const ExportSystemSnapshot& system : m_snapshot.systems)
            anyConsole = anyConsole || !system.info.usesMameDeps;
        if (!anyConsole)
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

        for (const ExportSystemSnapshot& system : m_snapshot.systems)
        {
            if (system.info.usesMameDeps)
                continue;
            const std::string tableKey = BiosHeadingMatch::Key(system.tableId);
            const std::string folderKey = BiosHeadingMatch::Key(system.folderName);
            std::set<std::string> listed;
            std::vector<std::string> names;
            std::size_t foundCount = 0;
            for (const BiosListSystem& entry : list.systems)
            {
                const std::string key = BiosHeadingMatch::Key(entry.heading);
                if (!(BiosHeadingMatch::Matches(system.info, key) || key == tableKey || key == folderKey))
                    continue;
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
                    names.push_back(*clean);
                    if (FindConsoleFile(file.path, system.folderName))
                        ++foundCount;
                }
            }
            // A system the lists do not name, or name with no file, says nothing: the lists are what a user's collection can use, and which
            // systems need a BIOS is not known here.
            if (listed.empty())
                continue;
            m_plan.consoleCounts.push_back({system.folderName, listed.size(), foundCount});
            if (foundCount == 0)
            {
                std::string first;
                for (std::size_t i = 0; i < names.size() && i < MaxNamedFiles; ++i)
                    first += (first.empty() ? "" : ", ") + names[i];
                ExportProblem problem;
                problem.kind = ExportProblemKind::MissingBios;
                problem.system = system.folderName;
                problem.message = std::format("none of its {} listed BIOS files is in a UseForBios source (first: {})", listed.size(), first);
                m_plan.problems.push_back(std::move(problem));
            }
        }
    }

    // The first UseForBios source that has the file (a path relative to the share); wanted at the same path. False when none has it.
    bool FindConsoleFile(const std::string& listed, const std::string& system)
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
            AddWanted(*clean, index, sharePath, *entry, system, {});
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

    // The list of a setting, or null with the reason in `failure`.
    std::shared_ptr<const MameDependencies> ReadList(const std::filesystem::path& file, std::string& failure) const
    {
        const std::expected<std::shared_ptr<const MameDependencies>, GenericData::Error> read = MameDependencyReader::ReadCached(file, m_cancel);
        if (read)
            return *read;
        failure = read.error().ToString();
        return nullptr;
    }

    // Reads the lists the exported arcade systems need into m_lists and says what is missing: MAME's list speaks for every arcade system, FBNeo's
    // (asked first) for fbneo and neogeo.
    void ReadArcadeLists(const std::vector<const ExportSystemSnapshot*>& arcade)
    {
        bool anyFbneo = false;
        bool anyMame = false;
        for (const ExportSystemSnapshot* system : arcade)
            (ArcadeLists::UsesFbneo(system->tableId) ? anyFbneo : anyMame) = true;
        const bool haveMameSetting = !m_snapshot.mameListXml.empty();
        const bool haveFbneoSetting = !m_snapshot.fbneoList.empty();
        if (!haveMameSetting && !haveFbneoSetting)
        {
            Note(ExportProblemKind::BiosSetup, {}, {}, "MameListXmlPath is not set in the Games Config, so arcade games are exported without their parent, BIOS and device sets");
            return;
        }
        std::string fbneoFailure;
        std::string mameFailure;
        if (anyFbneo && haveFbneoSetting)
            m_lists.fbneo = ReadList(m_snapshot.fbneoList, fbneoFailure);
        if (haveMameSetting && !Cancelled())
            m_lists.mame = ReadList(m_snapshot.mameListXml, mameFailure);
        if (Cancelled())
            return;

        if (!fbneoFailure.empty())
            Note(ExportProblemKind::BiosSetup, {}, {}, std::format("the FBNeo list '{}' cannot be used ({}), so {}", m_snapshot.fbneoList.generic_string(), fbneoFailure,
                                                              m_lists.mame ? "fbneo and neogeo sets are looked up in the MAME list only"
                                                                           : "fbneo and neogeo games are exported without their parent and BIOS sets"));
        if (!mameFailure.empty())
        {
            std::string_view effect = "arcade games are exported without their parent, BIOS and device sets";
            if (m_lists.fbneo)
                effect = anyMame ? "mame games are exported without their parent, BIOS and device sets" : "only FBNeo's list is used";
            Note(ExportProblemKind::BiosSetup, {}, {}, std::format("the MAME list '{}' cannot be used ({}), so {}", m_snapshot.mameListXml.generic_string(), mameFailure, effect));
        }
        else if (!haveMameSetting && anyMame)
            Note(ExportProblemKind::BiosSetup, {}, {}, "MameListXmlPath is not set in the Games Config, so mame games are exported without their parent, BIOS and device sets");

        if (m_lists.mame)
        {
            for (const std::string& note : m_lists.mame->notes)
                Note(ExportProblemKind::Note, {}, {}, "MAME list: " + note);
        }
        if (m_lists.fbneo)
        {
            for (const std::string& note : m_lists.fbneo->notes)
            {
                if (note != MameDependencyReader::NoDevicesNote)
                    Note(ExportProblemKind::Note, {}, {}, "FBNeo list: " + note);
            }
        }
    }

    // One note per system for the sets of its games that no list knows (no parent can be found for them). Only with FBNeo's list set: a project
    // without it hears nothing new.
    void NoteUnknownSets(const ExportSystemSnapshot& system)
    {
        if (m_snapshot.fbneoList.empty())
            return;
        std::set<std::string> seen;
        std::vector<std::string> unknown;
        for (const ExportGameSnapshot& game : system.games)
        {
            const std::string& path = game.values.romPath;
            if (!EndsWith(path, ".zip") && !EndsWith(path, ".7z"))
                continue;
            const std::string machine = MachineOf(path);
            if (m_lists.Find(system.tableId, machine) == nullptr && seen.insert(machine).second)
                unknown.push_back(machine);
        }
        if (unknown.empty())
            return;
        std::string first;
        for (std::size_t i = 0; i < unknown.size() && i < MaxNamedSets; ++i)
            first += (first.empty() ? "" : ", ") + unknown[i];
        Note(ExportProblemKind::Note, system.folderName, {},
             std::format("{} set(s) of included games are in no arcade list, so no parent or BIOS set is copied for them (first: {})", unknown.size(), first));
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
        ReadArcadeLists(arcade);
        if (Cancelled())
            return;

        std::set<std::string> foundSets;
        // A set no source has: who needs it first and how many games need it.
        struct Need
        {
            std::string system;
            std::string set;
            std::string firstGame;
            std::size_t games = 0;
        };
        std::map<std::string, Need> needs;
        std::set<std::string> allSets;
        for (const ExportSystemSnapshot* system : arcade)
        {
            if (!m_lists.Has(system->tableId))
                continue;
            NoteUnknownSets(*system);
            const bool mame = system->tableId == "mame";
            const std::string target = mame ? "bios/mame" : "bios/fbneo";
            for (const ExportGameSnapshot& game : system->games)
            {
                if (Cancelled())
                    return;
                const std::string machine = MachineOf(game.values.romPath);
                if (machine.empty())
                    continue;
                for (const std::string& set : m_lists.Closure(system->tableId, machine, mame))
                {
                    const std::string key = target + "/" + set;
                    allSets.insert(key);
                    if (Locate(*system, set, target).haveFile)
                    {
                        foundSets.insert(key);
                        continue;
                    }
                    Need& need = needs.try_emplace(key, Need{system->folderName, set, game.values.name, 0}).first->second;
                    ++need.games;
                }
            }
        }
        std::size_t missingCount = 0;
        for (const auto& [key, need] : needs)
        {
            if (foundSets.contains(key))
                continue;
            ++missingCount;
            ExportProblem problem;
            problem.kind = ExportProblemKind::MissingBios;
            problem.system = need.system;
            problem.game = need.firstGame;
            problem.message = std::format("the arcade dependency set '{}' is in no source (needed by {} game(s), the first is shown)", need.set, need.games);
            m_plan.problems.push_back(std::move(problem));
        }
        m_plan.arcadeSets = allSets.size();
        m_plan.arcadeMissing = missingCount;
        m_plan.arcadeFound = allSets.size() - missingCount;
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
    const SetLocation& Locate(const ExportSystemSnapshot& system, const std::string& set, const std::string& target)
    {
        const std::string& folderName = system.folderName;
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
            AddWanted(target + "/" + set + "." + location.extension, location.fileSource, location.filePath, location.fileEntry, folderName, set);
        if (m_lists.BiosHasDisk(system.tableId, set))
        {
            FindDirectory(location, folderName, set, target);
            if (location.haveDir)
                AddDirectory(location, target + "/" + set, folderName, set);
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

    void AddDirectory(const SetLocation& location, const std::string& destination, const std::string& system, const std::string& game)
    {
        if (const std::shared_ptr<const FileSource> source = m_sources.Get(location.dirSource))
            AddDirectoryTree(*source, location.dirSource, location.dirPath, destination, 0, system, game);
    }

    void AddDirectoryTree(const FileSource& source, std::size_t index, const std::string& directory, const std::string& destination, int depth, const std::string& system, const std::string& game)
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
                AddDirectoryTree(source, index, path, target, depth + 1, system, game);
            else if (entry.kind == FileKind::File)
                AddWanted(target, index, path, entry, system, game);
        }
    }

    const ExportSnapshot& m_snapshot;
    const ImportSourceSet& m_sources;
    const std::atomic<bool>* m_cancel;
    std::vector<std::size_t> m_biosSources;
    std::vector<std::size_t> m_arcadeSources;
    ArcadeLists m_lists;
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
