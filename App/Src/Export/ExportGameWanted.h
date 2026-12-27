#pragma once

#include <string>
#include <utility>
#include <vector>

namespace RetroManager
{

// What the sources gave one game: whether its ROM was found, the path its game list entry gets and the media it publishes.
struct ExportGameWanted
{
    bool romFound = false;
    // "./a/b.sfc": the game list's <path>. It differs from the game's RomPath when the ROM was found under another extension.
    std::string romPath;
    // Tag and "./path" below the system folder, for the media that a source has (and only those).
    std::vector<std::pair<std::string, std::string>> media;
};

} // namespace RetroManager
