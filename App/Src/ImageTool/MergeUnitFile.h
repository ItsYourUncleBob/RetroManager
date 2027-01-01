#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

struct MergeUnitFile
{
    // Share path in the image.
    std::string path;
    std::uint64_t size = 0;
};

} // namespace RetroManager
