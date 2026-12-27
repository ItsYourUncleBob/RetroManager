#pragma once

#include "Export/ExportDestinationView.h"
#include "Export/ExportManifest.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportSnapshot.h"
#include "Export/ExportWanted.h"

namespace RetroManager
{

// The plan of an export (pure: it reads the destination only through `view` and writes nothing). From the project's snapshot, what the
// sources hold (ExportWanted, including files other producers add), the destination's manifest and what is at the destination it decides,
// per file, add / replace / keep / remove (or forget / conflict), and for each system what its game list becomes (the merge is run here,
// in memory). The rules are in Docs/Design/Export.md; in short:
//   - a file is replaced or removed only when the manifest says RetroManager wrote it;
//   - a file is unchanged when its size and its modification time (to ExportFileTimes::Tolerance seconds) match the manifest and the
//     source still has the size and time the manifest recorded;
//   - a file at the destination that is not in the manifest, or that changed since, is never replaced: it is a Conflict;
//   - a manifest file that is no longer wanted is removed when it is still as written, and only forgotten when it is gone or was changed;
//   - nothing is removed at all when a source could not be read (the files may only be unavailable).
// The mode and the destination's flags decide which files are wanted (and which roles may be removed). ChangesOnly trusts the manifest for
// a file whose source is unchanged and does not look at the destination for it.
class ExportPlanner
{
public:
    ExportPlanner() = delete;

    [[nodiscard]] static ExportRunPlan Plan(const ExportSnapshot& snapshot, const ExportWanted& wanted, const ExportManifest& manifest, const ExportDestinationView& view);
};

} // namespace RetroManager
