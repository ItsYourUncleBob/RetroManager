#pragma once

#include <cstddef>
#include <string>

#include "Export/ExportFileRole.h"
#include "Export/ExportOrigin.h"

namespace RetroManager
{

// A file the destination is to have, and where it comes from.
struct ExportWantedFile
{
    static constexpr std::size_t NoSource = static_cast<std::size_t>(-1);

    // Relative to the destination root, clean ("roms/snes/Example Quest.sfc").
    std::string path;
    ExportFileRole role = ExportFileRole::Artifact;
    // The source file: its size and modification time are those the plan compares and the copy expects.
    ExportOrigin origin;
    // The index in ExportSnapshot::sources (the file is read from there at origin.sharePath).
    std::size_t sourceIndex = NoSource;
};

} // namespace RetroManager
