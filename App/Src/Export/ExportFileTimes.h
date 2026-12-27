#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

namespace RetroManager
{

// Modification times as the export keeps them: whole seconds since 1970 (UTC).
class ExportFileTimes
{
public:
    ExportFileTimes() = delete;

    // The two sides of a comparison may differ by this many seconds and still count as the same time (FAT stores 2-second steps, some
    // network shares round, and a file system may truncate instead of round).
    static constexpr std::int64_t Tolerance = 2;

    [[nodiscard]] static std::int64_t FromFileTime(std::filesystem::file_time_type time);
    [[nodiscard]] static std::filesystem::file_time_type ToFileTime(std::int64_t seconds);
    // The modification time of the file; nothing when it cannot be read.
    [[nodiscard]] static std::optional<std::int64_t> Of(const std::filesystem::path& file);
    // Sets it; false when the file system refuses.
    static bool Set(const std::filesystem::path& file, std::int64_t seconds);
    // True when the two times are within the tolerance. A time of 0 means "unknown" (a source that has no times) and matches anything.
    [[nodiscard]] static bool Match(std::int64_t a, std::int64_t b);
};

} // namespace RetroManager
