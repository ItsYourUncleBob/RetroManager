#pragma once

#include <string>

namespace RetroManager
{

// One file or folder that belongs to a game's ROM: a path relative to the system's folder in the source (clean, no leading "./").
struct RomArtifact
{
    std::string path;
    // A folder is copied whole, with everything below it.
    bool isDirectory = false;
};

} // namespace RetroManager
