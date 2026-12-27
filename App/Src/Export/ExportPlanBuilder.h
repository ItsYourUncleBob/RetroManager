#pragma once

#include <atomic>
#include <expected>
#include <vector>

#include "Error.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportSnapshot.h"
#include "Export/ExportWantedFile.h"

namespace RetroManager
{

// From a snapshot to a plan, on the calling thread (a worker or a test): reads the manifest and checks the destination folder, asks the
// sources what exists (ExportGatherer) and, when the destination takes BIOS files and the mode is Everything or ChangesOnly, which BIOS files
// there are (BiosPlanner), reads the destination (a listing of the system folders for Export Data and Export Metadata Only; a
// stat per file otherwise) and plans. Writes nothing. An Error means there is no plan: the manifest cannot be read (damaged, a newer
// version, a path in it that leaves the folder), the destination folder is not there, or the run was cancelled.
class ExportPlanBuilder
{
public:
    ExportPlanBuilder() = delete;

    // `extra`: files other producers want (the BIOS step); they are planned like the others. `cancel` may be null.
    [[nodiscard]] static std::expected<ExportRunPlan, GenericData::Error> Build(const ExportSnapshot& snapshot, const std::vector<ExportWantedFile>& extra,
                                                                                const std::atomic<bool>* cancel);
};

} // namespace RetroManager
