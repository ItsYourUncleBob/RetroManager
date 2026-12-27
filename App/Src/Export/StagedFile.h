#pragma once

#include <filesystem>

namespace RetroManager
{

// The shared half of "write a file safely": the name of the file the bytes go to first. A copy is written to "<target>.part-<random>" in
// the target's folder (same file system, so the final rename is atomic), checked, and only then renamed to its name; on any failure the
// part file is deleted. FileExtractor (image tool, browser) and ExportFileCopier (export) both use it.
class StagedFile
{
public:
    StagedFile() = delete;

    [[nodiscard]] static std::filesystem::path TemporaryPathFor(const std::filesystem::path& target);
    // True for a name TemporaryPathFor makes (so that a listing can ignore the leftovers of a crash).
    [[nodiscard]] static bool IsTemporaryName(const std::filesystem::path& name);
};

} // namespace RetroManager
