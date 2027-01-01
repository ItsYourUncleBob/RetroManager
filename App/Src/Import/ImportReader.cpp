#include "Import/ImportReader.h"

#include <format>
#include <set>

#include "Bios/MameDependencyReader.h"
#include "GameLists/GameListReader.h"
#include "Import/ImportMediaResolver.h"
#include "Import/ImportScanMerge.h"
#include "Import/RomScanner.h"
#include "Import/SystemFolderMap.h"

namespace RetroManager
{

void ImportReader::AddProblem(ImportListRead& read, const ImportSourceInfo& info, const ImportSystemSnapshot& system, std::string message)
{
    read.problems.push_back(ImportProblem{info.name, system.folderName, std::move(message)});
}

bool ImportReader::IsRead(const ImportSnapshot& snapshot, const ImportSourceInfo& source)
{
    if (!source.useInImport)
        return false;
    switch (snapshot.kind)
    {
    case ImportCommandKind::ImportData:
    case ImportCommandKind::ImportNewGames:
        return source.useForRoms || source.useForMetaData;
    case ImportCommandKind::PruneMissingGames: return source.useForRoms;
    case ImportCommandKind::UpdateMetadata: return source.useForMetaData;
    case ImportCommandKind::ImportGameIds: return source.useForRoms || source.useForMetaData;
    }
    return false;
}

bool ImportReader::SuppliesEntries(const ImportSnapshot& snapshot, const ImportSourceInfo& source)
{
    if (!source.SuppliesGames())
        return false;
    return snapshot.kind == ImportCommandKind::ImportData || snapshot.kind == ImportCommandKind::ImportNewGames || snapshot.kind == ImportCommandKind::PruneMissingGames;
}

ImportListRead ImportReader::ReadList(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex, std::size_t sourceIndex,
                                      const std::unordered_set<std::string>* wantedRomPaths, const std::atomic<bool>* cancel)
{
    ImportListRead read;
    const ImportSourceInfo& info = sources.Info(sourceIndex);
    if (!IsRead(snapshot, info))
        return read;
    read.attempted = true;
    const std::shared_ptr<const FileSource> source = sources.Get(sourceIndex);
    if (!source)
        return read;
    read.opened = true;

    const ImportSystemSnapshot& system = snapshot.systems[systemIndex];
    const SystemFolderMap folders;
    const std::string directory = folders.DirectoryFor(*source, system.folderName);
    const std::string listPath = directory + "/gamelist.xml";

    const bool hasList = source->IsFile(listPath);
    if (hasList)
    {
        std::expected<GameListResult, GenericData::Error> list = GameListReader::Load(*source, listPath);
        if (!list)
        {
            AddProblem(read, info, system, std::format("the game list cannot be read: {}", list.error().ToString()));
            return read;
        }
        read.found = true;
        read.hasGameList = true;
        read.entries.reserve(list->list.games.size());
        for (GameListEntry& entry : list->list.games)
            read.entries.push_back(ImportEntry{std::move(entry), false});
        for (const GameListProblem& problem : list->problems)
            AddProblem(read, info, system, std::format("game list entry {} ({}): {}", problem.entryIndex + 1, problem.romPath, problem.message));
    }
    std::vector<RomPlaylistLink> playlistLinks;
    // A source that supplies ROMs is scanned whether or not it has a list: a list (a stock one names a single game) says what it knows,
    // and every other ROM file of the folder is a game too. A source read for metadata only is never scanned.
    if (SuppliesEntries(snapshot, info))
    {
        if (system.info.extensions.empty())
        {
            if (!hasList && source->IsDirectory(directory))
                AddProblem(read, info, system, "the system is not in the system table (or has no ROM extensions), so its folder is not scanned");
            if (!hasList)
                return read;
        }
        else
        {
            RomScanOptions options;
            options.scanWhenGameListExists = true;
            std::expected<RomScanResult, GenericData::Error> scan = RomScanner::Scan(*source, system.info, folders, options, cancel);
            if (!scan)
            {
                // With a list the entries are still good; without one there is nothing to import.
                AddProblem(read, info, system, std::format("the folder cannot be scanned: {}", scan.error().ToString()));
                if (!hasList)
                    return read;
            }
            else
            {
                read.found = read.found || scan->directoryExists;
                read.scanned = true;
                ImportScanMerge::AddUncovered(read, *scan);
                playlistLinks = std::move(scan->playlistLinks);
                for (const std::string& warning : scan->warnings)
                    AddProblem(read, info, system, warning);
            }
        }
    }
    if (!hasList && !read.scanned)
        return read;
    if (SuppliesEntries(snapshot, info))
        ImportScanMerge::MarkParts(read, playlistLinks, system.info.isArcade || system.info.usesMameDeps);

    // Media of a metadata source that has no search pattern: the paths its entries record.
    if (info.SuppliesMetaData() && info.mediaSearchPattern.empty() && read.hasGameList)
    {
        ImportMediaResolver resolver(*source, info, system.folderName);
        std::size_t counter = 0;
        for (const ImportEntry& item : read.entries)
        {
            if (item.fromScan)
                continue;
            if (cancel != nullptr && (++counter % 256) == 0 && cancel->load())
                break;
            if (wantedRomPaths != nullptr && !wantedRomPaths->contains(item.entry.romPath))
                continue;
            if (read.media.contains(item.entry.romPath))
                continue;
            std::vector<ImportMediaFile> files = resolver.FromGameList(item.entry);
            if (!files.empty())
                read.media.emplace(item.entry.romPath, std::move(files));
        }
    }
    return read;
}

void ImportReader::ResolvePattern(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex, std::size_t sourceIndex,
                                  const std::vector<std::string>& romPaths, ImportListRead& into, const std::atomic<bool>* cancel)
{
    const ImportSourceInfo& info = sources.Info(sourceIndex);
    if (!info.SuppliesMetaData() || info.mediaSearchPattern.empty())
        return;
    const std::shared_ptr<const FileSource> source = sources.Get(sourceIndex);
    if (!source)
        return;
    into.attempted = true;
    into.opened = true;
    ImportMediaResolver resolver(*source, info, snapshot.systems[systemIndex].folderName);
    std::size_t counter = 0;
    for (const std::string& romPath : romPaths)
    {
        if (cancel != nullptr && (++counter % 256) == 0 && cancel->load())
            break;
        std::vector<ImportMediaFile> files = resolver.FromPattern(romPath);
        if (!files.empty())
            into.media[romPath] = std::move(files);
    }
}

std::vector<std::string> ImportReader::PatternRomPaths(const ImportSnapshot& snapshot, const ImportReadData& data, std::size_t systemIndex)
{
    std::set<std::string> paths;
    for (const ImportGameSnapshot& game : snapshot.systems[systemIndex].games)
    {
        if (!game.values.romPath.empty())
            paths.insert(game.values.romPath);
    }
    for (const ImportListRead& list : data.lists[systemIndex])
    {
        for (const ImportEntry& item : list.entries)
        {
            if (!item.entry.romPath.empty())
                paths.insert(item.entry.romPath);
        }
    }
    return std::vector<std::string>(paths.begin(), paths.end());
}

std::vector<ImportRelinkAnswer> ImportReader::FindRelinks(const ImportSnapshot& snapshot, const ImportSourceSet& sources, std::size_t systemIndex,
                                                          const std::vector<ImportRelinkQuery>& queries, const std::atomic<bool>* cancel)
{
    std::vector<ImportRelinkAnswer> answers;
    const std::string& folder = snapshot.systems[systemIndex].folderName;
    for (const ImportRelinkQuery& query : queries)
    {
        if (cancel != nullptr && cancel->load())
            break;
        for (std::size_t s = 0; s < sources.Count(); ++s)
        {
            // A file of the same base name in a source of extra games is another game (a hack is named like its original).
            if (!sources.Info(s).SuppliesGames() || sources.Info(s).newGamesNotIncluded)
                continue;
            const std::shared_ptr<const FileSource> source = sources.Get(s);
            if (!source)
                continue;
            const std::string found = source->FindFileByBaseName(folder, query.romPath);
            if (found.empty())
                continue;
            const bool hadDotSlash = query.romPath.starts_with("./");
            const std::string relative = hadDotSlash ? query.romPath.substr(2) : query.romPath;
            const std::size_t lastSlash = relative.rfind('/');
            const std::string directory = lastSlash == std::string::npos ? std::string() : relative.substr(0, lastSlash);
            const std::size_t foundSlash = found.rfind('/');
            const std::string newFile = foundSlash == std::string::npos ? found : found.substr(foundSlash + 1);
            std::string newRelative = directory.empty() ? newFile : directory + "/" + newFile;
            if (hadDotSlash)
                newRelative = "./" + newRelative;
            answers.push_back(ImportRelinkAnswer{query.gameId, s, std::move(newRelative)});
            break;
        }
    }
    return answers;
}

bool ImportReader::ImportsArcadeSets(const ImportSnapshot& snapshot, const ImportReadData& data, ArcadeSystems which)
{
    if (snapshot.kind != ImportCommandKind::ImportData && snapshot.kind != ImportCommandKind::ImportNewGames)
        return false;
    for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
    {
        if (!snapshot.systems[s].info.usesMameDeps)
            continue;
        if (which != ArcadeSystems::Any && ArcadeLists::UsesFbneo(snapshot.systems[s].tableId) != (which == ArcadeSystems::Fbneo))
            continue;
        for (std::size_t r = 0; r < snapshot.sources.size(); ++r)
        {
            if (snapshot.sources[r].SuppliesGames() && data.lists[s][r].found)
                return true;
        }
    }
    return false;
}

void ImportReader::ReadArcadeLists(const ImportSnapshot& snapshot, ImportReadData& data, const std::atomic<bool>* cancel)
{
    if (!snapshot.mameListXml.empty() && (cancel == nullptr || !cancel->load()) && ImportsArcadeSets(snapshot, data))
        data.arcade.mame = ReadArcadeList(snapshot.mameListXml, "MAME", data, cancel);
    if (!snapshot.fbneoList.empty() && (cancel == nullptr || !cancel->load()) && ImportsArcadeSets(snapshot, data, ArcadeSystems::Fbneo))
        data.arcade.fbneo = ReadArcadeList(snapshot.fbneoList, "FBNeo", data, cancel);
}

std::shared_ptr<const MameDependencies> ImportReader::ReadArcadeList(const std::filesystem::path& file, std::string_view label, ImportReadData& data,
                                                                     const std::atomic<bool>* cancel)
{
    std::expected<std::shared_ptr<const MameDependencies>, GenericData::Error> read = MameDependencyReader::ReadCached(file, cancel);
    if (read)
        return std::move(*read);
    if (cancel == nullptr || !cancel->load())
        data.problems.push_back(ImportProblem{{}, {}, std::format("the {} list '{}' cannot be used ({}), so BIOS, device and parent sets are not recognised by it", label,
                                                                  file.generic_string(), read.error().ToString())});
    return nullptr;
}

ImportReadData ImportReader::ReadAll(const ImportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel)
{
    ImportReadData data;
    data.lists.resize(snapshot.systems.size());
    // For selected games only their ROM paths need media.
    std::vector<std::unordered_set<std::string>> wanted(snapshot.systems.size());
    if (snapshot.onlySelectedGames)
    {
        for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
        {
            for (const ImportGameSnapshot& game : snapshot.systems[s].games)
                wanted[s].insert(game.values.romPath);
        }
    }
    for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
    {
        data.lists[s].resize(sources.Count());
        for (std::size_t r = 0; r < sources.Count(); ++r)
        {
            if (cancel != nullptr && cancel->load())
                return data;
            data.lists[s][r] = ReadList(snapshot, sources, s, r, snapshot.onlySelectedGames ? &wanted[s] : nullptr, cancel);
        }
    }
    for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
    {
        const std::vector<std::string> paths = PatternRomPaths(snapshot, data, s);
        for (std::size_t r = 0; r < sources.Count(); ++r)
        {
            if (cancel != nullptr && cancel->load())
                return data;
            ResolvePattern(snapshot, sources, s, r, paths, data.lists[s][r], cancel);
        }
    }
    data.problems = sources.Problems();
    ReadArcadeLists(snapshot, data, cancel);
    return data;
}

} // namespace RetroManager
