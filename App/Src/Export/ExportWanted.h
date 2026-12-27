#pragma once

#include <vector>

#include "Export/ExportBiosCount.h"
#include "Export/ExportProblem.h"
#include "Export/ExportSystemWanted.h"
#include "Export/ExportWantedFile.h"

namespace RetroManager
{

// What the sources hold of what the project wants exported: the output of ExportGatherer, the input of the planner.
struct ExportWanted
{
    // One per system of the snapshot, in its order.
    std::vector<ExportSystemWanted> systems;
    // Files other producers want (the BIOS step); not tied to a system.
    std::vector<ExportWantedFile> extra;
    std::vector<ExportProblem> problems;
    std::vector<ExportBiosCount> biosCounts;
    // A source could not be opened or read, so "not found" may only mean "not available": the plan removes nothing.
    bool sourceFailure = false;
};

} // namespace RetroManager
