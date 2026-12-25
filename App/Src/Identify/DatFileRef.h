#pragma once

#include <filesystem>

namespace RetroManager
{

// A DAT file to read and which settings it came from.
struct DatFileRef
{
    std::filesystem::path path;
    // 0: the user's DatPaths; 1: the libretro database.
    int group = 0;
};

} // namespace RetroManager
