#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "GameLists/SourceGameListGame.h"

namespace RetroManager
{

// The games of one system that one folder source holds.
struct SourceGameListSystem
{
    // The system's folder name in the project (the item name of the RetroSystem).
    std::string folderName;
    // Included games whose ROM came from the source.
    std::vector<SourceGameListGame> games;
    // Games of the source that are not included in the project: they are not written.
    std::size_t excludedGames = 0;
};

} // namespace RetroManager
