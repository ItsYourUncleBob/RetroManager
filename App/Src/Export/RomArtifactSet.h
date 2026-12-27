#pragma once

#include <string>
#include <vector>

#include "Export/RomArtifact.h"

namespace RetroManager
{

// Everything one game's ROM consists of in one source.
struct RomArtifactSet
{
    // False when the ROM path names nothing the source has (nothing else is filled in then).
    bool found = false;
    // The file or folder the game list's <path> names, relative to the system folder; the files of it get the role Rom.
    std::string primaryPath;
    // The primary first, then what belongs to it; each once.
    std::vector<RomArtifact> artifacts;
    // Things left out and why (a disc the playlist names that is not there, an entry that leaves the system's folder).
    std::vector<std::string> notes;
};

} // namespace RetroManager
