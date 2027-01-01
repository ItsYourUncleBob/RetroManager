#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ImageTool/MergeUnitFile.h"

namespace RetroManager
{

// One game of an image with every file it needs (MergeUnitBuilder).
struct MergeUnit
{
    // The start file, or the folder of a game that is a folder.
    std::string root;
    bool folder = false;
    // The files that are there; the root first when it is a file.
    std::vector<MergeUnitFile> files;
    // Files that are named or linked and cannot be had (share paths).
    std::vector<std::string> missing;
    // A ScummVM start file without its game folder.
    bool noGameFolder = false;

    std::uint64_t Bytes() const
    {
        std::uint64_t bytes = 0;
        for (const MergeUnitFile& file : files)
            bytes += file.size;
        return bytes;
    }
};

} // namespace RetroManager
