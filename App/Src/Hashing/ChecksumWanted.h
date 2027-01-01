#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// One entry of a list to fill.
struct ChecksumWanted
{
    // The position among the <game> elements.
    std::size_t game = 0;
    // The key of the request that hashes its file.
    std::string key;
    bool needsCrc32 = false;
    bool needsMd5 = false;
};

} // namespace RetroManager
