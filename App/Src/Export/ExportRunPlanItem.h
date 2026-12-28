#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "Export/ExportAction.h"
#include "Export/ExportFileRole.h"
#include "Export/ExportOrigin.h"
#include "Export/ExportWantedFile.h"

namespace RetroManager
{

// One file of the plan.
struct ExportRunPlanItem
{
    // Relative to the destination root.
    std::string path;
    ExportAction action = ExportAction::Keep;
    ExportFileRole role = ExportFileRole::Artifact;
    // Bytes to copy (Add, Replace), to delete (Remove) or the size of the file (Keep). For a composed picture that is to be written it is an
    // estimate (`sizeEstimated`: the real size is known when it has been composed).
    std::uint64_t size = 0;
    bool sizeEstimated = false;
    // Add and Replace of a composed picture: the plan it is composed from.
    std::shared_ptr<const MixPlan> plan;
    // Why, in a few words ("source changed", "no longer wanted", "not written by RetroManager").
    std::string reason;
    // Add and Replace: where the bytes come from. Keep with `adopt`: the record to put in the manifest.
    ExportOrigin origin;
    std::size_t sourceIndex = ExportWantedFile::NoSource;
    // The system and game the file belongs to (see ExportWantedFile); for a Remove the ones the manifest recorded (empty for a record made
    // before they were recorded).
    std::string system;
    std::string game;
    // Keep only: the file is at the destination as wanted but the manifest does not say so (an export that was interrupted, or the
    // destination changed in a way that leaves it identical to the source): the manifest records it as written by RetroManager.
    bool adopt = false;
};

} // namespace RetroManager
