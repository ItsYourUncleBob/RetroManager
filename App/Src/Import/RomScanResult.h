#pragma once

#include <string>
#include <vector>

#include "Import/RomCandidate.h"
#include "Import/RomPlaylistLink.h"

namespace RetroManager
{

struct RomScanResult
{
    // The system's folder in the source.
    std::string systemDirectory;
    // False when the source has no folder for the system (not an error).
    bool directoryExists = false;
    // True when the folder holds a gamelist.xml: the import reads the list instead of the scan.
    bool hasGameList = false;
    // The share path of that list ("/roms/snes/gamelist.xml"), empty when there is none.
    std::string gameListPath;
    // The candidates sorted by relative path.
    std::vector<RomCandidate> roms;
    // Things that did not stop the scan: a folder that could not be listed, a playlist that could not be read.
    std::vector<std::string> warnings;
    // Candidates left out of `roms` because an .m3u, .cue or .gdi names them, sorted the same way, and their number.
    std::vector<RomCandidate> parts;
    std::size_t hiddenByPlaylist = 0;
    // Every file a playlist names, whatever its type and whether or not the playlist is a candidate.
    std::vector<RomPlaylistLink> playlistLinks;
};

} // namespace RetroManager
