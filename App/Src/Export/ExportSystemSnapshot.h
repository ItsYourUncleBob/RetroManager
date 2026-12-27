#pragma once

#include <string>
#include <vector>

#include "Export/ExportGameSnapshot.h"
#include "Systems/RetroSystemInfo.h"
#include "UniqueId.h"

namespace RetroManager
{

// An included system with at least one included game.
struct ExportSystemSnapshot
{
    GenericData::UniqueId id;
    // The item name of the RetroSystem: the folder name below roms (in the sources and at the destination).
    std::string folderName;
    // The id in the system table ("snes"): the RetroSystem's System, or its name when that is empty. Not the folder name when they differ.
    std::string tableId;
    RetroSystemInfo info;
    bool isKnownSystem = false;
    // Only the included games, in the order of the project.
    std::vector<ExportGameSnapshot> games;
};

} // namespace RetroManager
