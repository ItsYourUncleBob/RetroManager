#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Export/ExportFailure.h"
#include "Export/ExportMode.h"
#include "Export/ExportProblem.h"
#include "Export/ExportRemovedFile.h"

namespace RetroManager
{

// What an export did.
struct ExportRunResult
{
    ExportMode mode = ExportMode::Everything;
    // The run was cancelled: files copied so far are in the manifest, no partial file is left, nothing was removed.
    bool cancelled = false;
    // Something did not work (see `failures`, `error`, and the problems marked as failures): the export is not complete.
    bool failed = false;
    // The run could not start or could not finish (the destination folder is not there, the manifest could not be saved).
    std::string error;

    std::size_t added = 0;
    std::size_t replaced = 0;
    std::size_t kept = 0;
    std::size_t removed = 0;
    std::size_t forgotten = 0;
    std::size_t conflicts = 0;
    std::uint64_t bytesCopied = 0;
    std::uint64_t bytesRemoved = 0;
    std::size_t gameListsWritten = 0;
    std::size_t gameListsKept = 0;
    std::size_t entriesAdded = 0;
    std::size_t entriesUpdated = 0;
    std::size_t entriesRemoved = 0;
    std::vector<ExportFailure> failures;
    std::vector<ExportProblem> problems;
    // The files deleted from the destination, in plan order (the log names them).
    std::vector<ExportRemovedFile> removedFiles;
    double seconds = 0.0;

    // "Copied 12 file(s) (3.2 GB), replaced 1, removed 4; 2 game list(s) written; 2 failed" and the like.
    [[nodiscard]] std::string SummaryText() const;
    // The one line for Destination.LastExport: "2026-12-26 14:30 Export Data: copied ...". `nowSeconds` is seconds since 1970.
    [[nodiscard]] std::string LastExportText(std::int64_t nowSeconds) const;
    // The name of the mode as the commands call it.
    [[nodiscard]] static std::string ModeName(ExportMode mode);
};

} // namespace RetroManager
