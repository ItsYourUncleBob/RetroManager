#pragma once

#include <cstdint>
#include <string>

#include "Export/ExportFileRole.h"
#include "Export/ExportOrigin.h"

namespace RetroManager
{

// One file RetroManager wrote to a destination, as the manifest records it: what it looked like right after it was written.
struct ExportManifestFile
{
    // Relative to the destination root, forward slashes ("roms/snes/Example Quest.sfc").
    std::string path;
    std::uint64_t size = 0;
    // Seconds since 1970 of the file's modification time at the destination.
    std::int64_t time = 0;
    ExportFileRole role = ExportFileRole::Artifact;
    ExportOrigin origin;
    // The system's id and the game's name the file belongs to; empty when not known (a record written before they were recorded, or a
    // file that belongs to no game). Only shown to the user: nothing decides on them.
    std::string system;
    std::string game;
};

} // namespace RetroManager
