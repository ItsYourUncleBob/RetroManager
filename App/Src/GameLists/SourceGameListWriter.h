#pragma once

#include <filesystem>

#include "GameLists/SourceGameListSource.h"
#include "GameLists/SourceGameListSystemResult.h"

namespace RetroManager
{

// Writes the gamelist.xml of one system of a folder source into the source's roms folder for the system, from the project's games, with the
// writer and the tag rules of the export's game lists (GameListMerger over an empty list: every project value that is set, the media tags of
// the media the source holds, paths below the system folder as "./a/b.sfc"). Rules:
//   - a folder that does not exist is reported and skipped, never created (the source folder, then the system folder);
//   - an entry is written for a game only when its ROM is in the folder, and a media tag only when its file is (counted in the result);
//   - an existing gamelist.xml is replaced; it is first copied to gamelist.xml.bak, but only when no gamelist.xml.bak exists yet, so the
//     first original is never lost;
//   - the text goes to a part file and is renamed over gamelist.xml; a gamelist.xml that is read-only, or any failure, leaves the old file as
//     it was (and is reported as skipped).
// Nothing is written outside the system's folder. Safe from any thread.
class SourceGameListWriter
{
public:
    SourceGameListWriter() = delete;

    [[nodiscard]] static SourceGameListSystemResult Write(const SourceGameListSource& source, const SourceGameListSystem& system);

    // The system's folder in the source: "<location>/roms/<system>" when "<location>/roms" is a folder, else "<location>/<system>".
    [[nodiscard]] static std::filesystem::path SystemFolder(const std::filesystem::path& location, const std::string& systemFolderName);
};

} // namespace RetroManager
