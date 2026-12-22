#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace RetroManager
{

// What an export did.
struct ExportResult
{
    bool cancelled = false;
    // Nothing could be exported (the source path is not what was asked for, the destination cannot be made); see `error`.
    bool failed = false;
    std::string error;
    std::size_t filesWritten = 0;
    std::size_t foldersCreated = 0;
    std::uint64_t bytesWritten = 0;
    // What was left out on purpose, one line each ("/roms/x: link to a folder (not exported)").
    std::vector<std::string> skipped;
    // What went wrong for single files, one line each; the export went on with the rest.
    std::vector<std::string> failures;

    [[nodiscard]] bool Succeeded() const { return !failed && !cancelled && failures.empty(); }
    // A few sentences for the log; the lists follow one per line.
    [[nodiscard]] std::string SummaryText() const;
};

} // namespace RetroManager
