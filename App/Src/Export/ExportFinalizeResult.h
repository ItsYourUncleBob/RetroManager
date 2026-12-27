#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Export/ExportFailure.h"
#include "Export/ExportProblem.h"
#include "Export/ExportRemovedFile.h"

namespace RetroManager
{

// What the last step of an export (removals, game lists, manifest) did.
struct ExportFinalizeResult
{
    std::size_t removed = 0;
    std::size_t forgotten = 0;
    std::uint64_t bytesRemoved = 0;
    std::size_t gameListsWritten = 0;
    std::size_t gameListsKept = 0;
    std::size_t entriesAdded = 0;
    std::size_t entriesUpdated = 0;
    std::size_t entriesRemoved = 0;
    std::vector<ExportFailure> failures;
    std::vector<ExportProblem> problems;
    // The files deleted, in plan order.
    std::vector<ExportRemovedFile> removedFiles;
};

} // namespace RetroManager
