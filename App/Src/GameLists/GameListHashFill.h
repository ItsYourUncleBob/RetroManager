#pragma once

#include <cstddef>
#include <string>

namespace RetroManager
{

// The values to put into one <game>.
struct GameListHashFill
{
    // The position of the entry among the <game> elements, from 0.
    std::size_t game = 0;
    // Upper-case hex; empty leaves the field as it is.
    std::string crc32;
    std::string md5;
};

} // namespace RetroManager
