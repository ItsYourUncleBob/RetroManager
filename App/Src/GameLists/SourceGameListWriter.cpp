#include "GameLists/SourceGameListWriter.h"

#include <format>
#include <system_error>

#include "Export/RomArtifacts.h"
#include "FileUtil.h"
#include "GameLists/GameListMerger.h"
#include "Import/ImportMediaKinds.h"
#include "Path.h"

namespace RetroManager
{

namespace fs = std::filesystem;
using GenericData::Path;

namespace
{

bool IsFile(const fs::path& path)
{
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

SourceGameListSystemResult Skip(SourceGameListSystemResult result, std::string reason)
{
    result.outcome = SourceGameListOutcome::Skipped;
    result.reason = std::move(reason);
    result.gamesWritten = 0;
    return result;
}

} // namespace

fs::path SourceGameListWriter::SystemFolder(const fs::path& location, const std::string& systemFolderName)
{
    std::error_code ec;
    if (fs::is_directory(location / "roms", ec))
        return location / "roms" / Path::FromUtf8(systemFolderName);
    return location / Path::FromUtf8(systemFolderName);
}

SourceGameListSystemResult SourceGameListWriter::Write(const SourceGameListSource& source, const SourceGameListSystem& system)
{
    SourceGameListSystemResult result;
    result.sourceName = source.name;
    result.systemFolder = system.folderName;
    result.gamesExcluded = system.excludedGames;

    std::error_code ec;
    if (!fs::is_directory(source.location, ec))
        return Skip(std::move(result), std::format("the source folder does not exist: {}", Path::ToUtf8(source.location)));
    const fs::path folder = SystemFolder(source.location, system.folderName);
    result.folder = Path::ToUtf8(folder);
    if (!fs::is_directory(folder, ec))
        return Skip(std::move(result), std::format("the system folder does not exist (it is not created): {}", result.folder));

    // The games that are really there.
    GameListMergeInput input;
    input.hasExisting = false;
    input.writeMedia = true;
    input.keepDeviceState = false;
    for (const SourceGameListGame& game : system.games)
    {
        const std::string clean = RomArtifacts::CleanGameListPath(game.values.romPath);
        if (clean.empty() || !IsFile(folder / Path::FromUtf8(clean)))
        {
            ++result.gamesWithoutRom;
            continue;
        }
        GameListMergeGame item;
        item.values = &game.values;
        item.makeFavorite = game.makeFavorite;
        item.makeKidGame = game.makeKidGame;
        item.path = "./" + clean;
        for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        {
            if (game.values.media[i].empty())
                continue;
            const std::string mediaClean = RomArtifacts::CleanGameListPath(game.values.media[i]);
            if (mediaClean.empty() || !IsFile(folder / Path::FromUtf8(mediaClean)))
            {
                ++result.mediaMissing;
                continue;
            }
            item.media.emplace_back(std::string(ImportMediaKinds::Tag(i)), "./" + mediaClean);
        }
        input.games.push_back(std::move(item));
    }
    if (input.games.empty())
        return Skip(std::move(result), "no game of this source has its ROM in the folder");

    const std::expected<GameListMergeResult, GenericData::Error> merged = GameListMerger::Merge(input);
    if (!merged)
        return Skip(std::move(result), "the game list could not be made: " + merged.error().ToString());

    const fs::path target = folder / "gamelist.xml";
    const fs::path backup = folder / "gamelist.xml.bak";
    const bool hasOriginal = IsFile(target);
    if (hasOriginal)
    {
        if (!fs::is_regular_file(target, ec))
            return Skip(std::move(result), "gamelist.xml is not a file; it was not changed");
        if (GenericData::FileUtil::IsReadOnly(target))
            return Skip(std::move(result), "the existing gamelist.xml is read-only; it was not changed");
        if (IsFile(backup))
        {
            result.backup = SourceGameListBackup::Kept;
        }
        else
        {
            fs::copy_file(target, backup, fs::copy_options::none, ec);
            if (ec)
                return Skip(std::move(result), std::format("gamelist.xml.bak could not be made ({}); gamelist.xml was not changed", ec.message()));
            result.backup = SourceGameListBackup::Made;
        }
    }
    const std::expected<void, GenericData::Error> written = GenericData::FileUtil::WriteTextFileAtomic(target, merged->text);
    if (!written)
        return Skip(std::move(result), "gamelist.xml could not be written: " + written.error().ToString());
    result.outcome = SourceGameListOutcome::Written;
    result.gamesWritten = input.games.size();
    return result;
}

} // namespace RetroManager
