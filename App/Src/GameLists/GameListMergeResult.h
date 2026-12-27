#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

struct GameListMergeResult
{
    // The whole new gamelist.xml.
    std::string text;
    std::size_t added = 0;
    // Entries that were there and are now different from before.
    std::size_t updated = 0;
    std::size_t removed = 0;
};

} // namespace RetroManager
