#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolProgress.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// One run of extract or extract-tree: extracts files one after the other (FileExtractor), writes a line for each, counts, and ends
// with the summary line. The target folder is created with the first file.
class ExtractSession
{
public:
    ExtractSession(ImageToolContext& context, const FileSource& source, std::filesystem::path imagePath, std::filesystem::path target,
                   ImageToolProgress& progress, std::string_view command);

    // Extracts one file to `<target>/<parts>`. `parts` are the names of the path below the target. Returns false when the run was
    // cancelled (nothing more should be done).
    [[nodiscard]] bool ExtractFile(std::string_view sharePath, const std::vector<std::string>& parts);
    // A path that cannot be extracted for a reason found before (a failure line, counted).
    void Fail(std::string_view sharePath, std::string_view message);
    // Something left out on purpose (a link to a folder, a link that leads nowhere): a line, not a failure.
    void Skip(std::string_view sharePath, std::string_view reason);

    // Writes the summary line and returns the exit code: 0, or 1 when anything failed or the run was cancelled.
    [[nodiscard]] int Finish();

private:
    ImageToolContext& m_context;
    const FileSource& m_source;
    std::filesystem::path m_imagePath;
    std::filesystem::path m_target;
    ImageToolProgress& m_progress;
    std::string m_command;
    std::chrono::steady_clock::time_point m_start;
    std::uint64_t m_copied = 0;
    std::uint64_t m_present = 0;
    std::uint64_t m_conflicts = 0;
    std::uint64_t m_failures = 0;
    std::uint64_t m_skipped = 0;
    std::uint64_t m_bytes = 0;
    bool m_cancelled = false;
};

} // namespace RetroManager
