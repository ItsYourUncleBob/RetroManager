#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

#include "Browser/BrowserTaskState.h"
#include "Browser/ExportResult.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Copies one file out of a source (an image or a folder) to a local file. It writes to a temporary name beside the destination
// ("<name>.part") and renames it when the whole file was written, so a cancelled or failed export leaves no half file under the real
// name (and an existing file of that name stays as it was until the new one is complete). Does not check the destination against the
// sources of the project: the caller does (ExportDestination).
class FileExporter
{
public:
    FileExporter() = delete;

    // `state` may be null; its cancel flag is polled between blocks and the byte counter is advanced. `setTotals` (a single export) also
    // sets the totals and counts the file; a directory export passes false and keeps its own totals.
    [[nodiscard]] static ExportResult ExportFile(const FileSource& source, std::string_view sharePath, const std::filesystem::path& destination,
                                                 BrowserTaskState* state, bool setTotals = true);

    // The suffix of the temporary name.
    static constexpr const char* TemporarySuffix = ".part";
};

} // namespace RetroManager
