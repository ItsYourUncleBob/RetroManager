#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "Export/ExportFileRole.h"
#include "Export/ExportOrigin.h"
#include "Imaging/MixPlan.h"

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
    // Composed origin only: the plan the picture is composed from. `origin.size` is then an estimate (`sizeEstimated`).
    std::shared_ptr<const MixPlan> plan;
    bool sizeEstimated = false;
    // The index in ExportSnapshot::sources (the file is read from there at origin.sharePath).
    std::size_t sourceIndex = NoSource;
    // What the file belongs to, for the plan dialog and the manifest: the system's id (the roms folder name) and the game's name in the
    // project. Both empty when the file is not tied to a system; the game is empty for a system's own files (text files, the BIOS of a
    // console). A BIOS file of an arcade set names the set as its game.
    std::string system;
    std::string game;
};

} // namespace RetroManager
