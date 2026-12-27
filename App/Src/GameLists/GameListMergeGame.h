#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Import/ImportGameValues.h"

namespace RetroManager
{

// One project game to put into a gamelist.xml. The values are not copied: the caller keeps them alive for the merge.
struct GameListMergeGame
{
    const ImportGameValues* values = nullptr;
    bool makeFavorite = false;
    bool makeKidGame = false;
    // The <path> to write and to find the existing entry by: "./a/b.sfc".
    std::string path;
    // The media the destination has for the game: tag and "./path". Only those are written (never a path to a file that is not there).
    std::vector<std::pair<std::string, std::string>> media;
};

} // namespace RetroManager
