#pragma once

#include <vector>

#include "Import/ImportCommandKind.h"
#include "Import/ImportOptions.h"
#include "Import/ImportSourceInfo.h"
#include "UniqueId.h"

namespace RetroManager
{

// What the user asked for.
struct ImportRequest
{
    ImportCommandKind kind = ImportCommandKind::ImportData;
    // The RetroSystem items the command works on; empty means every system of the project. Import New Games and Prune Missing Games
    // are for one system: the caller passes it.
    std::vector<GenericData::UniqueId> systems;
    // Update Metadata of selected games: only these RetroGame items (their systems are used; `systems` is ignored). Empty: the games
    // of `systems` that are included.
    std::vector<GenericData::UniqueId> games;
    ImportOptions options;
    // Import Game IDs Only reads these instead of the project's sources when not empty (the old command asked for a roms folder).
    std::vector<ImportSourceInfo> sourcesOverride;
};

} // namespace RetroManager
