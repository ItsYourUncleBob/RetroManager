#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "GameLists/GameListEntry.h"
#include "Import/ImportMediaFile.h"
#include "Import/ImportSourceInfo.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Finds the media files a source has for a game (the old ResolveMediaForGame and ResolveMediaByPattern): by the paths the gamelist
// records, filtered by the source's metadata map, or by searching a pattern such as media/{Tag}/{GameName}.*. It asks the source
// whether files exist, so it runs on a worker. One resolver is for one source and one system and one thread; it remembers the
// directories it has listed.
class ImportMediaResolver
{
public:
    // `systemFolder` is the system's folder name in the source.
    ImportMediaResolver(const FileSource& source, const ImportSourceInfo& info, std::string systemFolder);

    // The media of a gamelist entry (the source has no search pattern): the paths in the entry, filtered by the map. A path to a file
    // the source does not have is dropped, so that a dangling entry cannot win a tag a later source really has. A manual that no entry
    // names is looked for in manuals/<name>.*.
    [[nodiscard]] std::vector<ImportMediaFile> FromGameList(const GameListEntry& entry);

    // The media found by the source's search pattern for the ROM at `romPath` (its base name is {GameName}).
    [[nodiscard]] std::vector<ImportMediaFile> FromPattern(std::string_view romPath);

    // Case-insensitive match of a file name against a pattern with * and ? (a text with neither must be equal).
    [[nodiscard]] static bool GlobMatches(std::string_view pattern, std::string_view name);
    // The ROM's file name without its last extension ("./Disc/Game (USA).cue" gives "Game (USA)").
    [[nodiscard]] static std::string BaseName(std::string_view romPath);

private:
    struct Directory
    {
        bool exists = false;
        // The files of the directory sorted by lower-case name, with their real names.
        std::vector<std::pair<std::string, std::string>> files;
    };

    const Directory& List(const std::string& relativeDirectory);
    // The first file of the directory that matches the glob (by real name order), as a path relative to the system folder.
    std::string FindByGlob(const std::string& directory, const std::string& glob);
    // True when the source has the file: answered from the (cached) listing of its directory, with a stat only when a name differs in case.
    bool FileExists(const std::string& relativePath);
    std::string FindWithPattern(const std::string& pattern, std::string_view tag, const std::string& baseName);
    void AddManualFallback(std::vector<ImportMediaFile>& result, std::string_view romPath, bool manualExcluded);

    const FileSource& m_source;
    const ImportSourceInfo& m_info;
    std::string m_systemFolder;
    std::map<std::string, Directory> m_directories;
};

} // namespace RetroManager
