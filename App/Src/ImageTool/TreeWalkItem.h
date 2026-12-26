#pragma once

#include <string>

#include "Sources/FileEntry.h"

namespace RetroManager
{

// One thing found by TreeWalker.
struct TreeWalkItem
{
    // The full share path ("/roms/snes/Game.sfc") and the path below the folder that was walked ("snes/Game.sfc").
    std::string path;
    std::string relativePath;
    // The entry as the source reports it (a symbolic link has the kind and size of its target).
    FileEntry entry;
    // Set instead of `entry` when something could not be read (a damaged directory); `path` says where.
    bool failed = false;
    std::string error;
};

} // namespace RetroManager
