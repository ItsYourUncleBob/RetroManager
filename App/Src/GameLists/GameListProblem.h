#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// Something wrong in one entry of a gamelist.xml that did not stop the reading: a number that is not one, an entry without a path.
struct GameListProblem
{
    // Position of the entry among the <game> elements (0-based); folders are counted among the <folder> elements and have isFolder.
    std::size_t entryIndex = 0;
    bool isFolder = false;
    // The entry's <path> (may be empty).
    std::string romPath;
    std::string message;
};

} // namespace RetroManager
