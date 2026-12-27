#pragma once

#include "Export/ExportMode.h"
#include "UniqueId.h"

namespace RetroManager
{

// What the user asked for: one export of the project to one destination.
struct ExportRequest
{
    // The Destination item of the project.
    GenericData::UniqueId destination;
    ExportMode mode = ExportMode::Everything;
};

} // namespace RetroManager
