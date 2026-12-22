#pragma once

#include <filesystem>
#include <string_view>

#include "Browser/BrowserTaskState.h"
#include "Browser/ExportPlan.h"
#include "Browser/ExportResult.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Copies a directory of a source, with everything below it, into a new folder `<destinationFolder>/<folderName>`.
//
// Links: a link to a file is exported as that file's content under the link's name; a link to a folder, a broken link, a link loop and
// anything that is neither file nor folder is not exported and is listed in `skipped`. A name that is not safe on this computer
// (ExportNames) is skipped and listed. A file that fails (a read error, a name the platform refuses) is listed in `failures` and the
// export goes on. A file that already exists at the destination is replaced. Every file is written through FileExporter (temporary name,
// rename). Does not check the destination against the sources of the project: the caller does (ExportDestination).
class DirectoryExporter
{
public:
    DirectoryExporter() = delete;

    // Walks the directory (listing folders is I/O); the first half of ExportDirectory, separate for tests.
    [[nodiscard]] static ExportPlan Plan(const FileSource& source, std::string_view sharePath, BrowserTaskState* state);
    [[nodiscard]] static ExportResult ExportDirectory(const FileSource& source, std::string_view sharePath, const std::filesystem::path& destinationFolder,
                                                      std::string_view folderName, BrowserTaskState* state);

    static constexpr int MaxDepth = 64;
};

} // namespace RetroManager
