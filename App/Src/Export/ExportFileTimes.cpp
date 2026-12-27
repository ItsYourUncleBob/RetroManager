#include "Export/ExportFileTimes.h"

#include <chrono>
#include <system_error>

namespace RetroManager
{

std::int64_t ExportFileTimes::FromFileTime(std::filesystem::file_time_type time)
{
    const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
    return std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
}

std::filesystem::file_time_type ExportFileTimes::ToFileTime(std::int64_t seconds)
{
    const std::chrono::system_clock::time_point system{std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::seconds(seconds))};
    return std::chrono::clock_cast<std::filesystem::file_time_type::clock>(system);
}

std::optional<std::int64_t> ExportFileTimes::Of(const std::filesystem::path& file)
{
    std::error_code ec;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, ec);
    if (ec)
        return std::nullopt;
    return FromFileTime(time);
}

bool ExportFileTimes::Set(const std::filesystem::path& file, std::int64_t seconds)
{
    std::error_code ec;
    std::filesystem::last_write_time(file, ToFileTime(seconds), ec);
    return !ec;
}

bool ExportFileTimes::Match(std::int64_t a, std::int64_t b)
{
    if (a == 0 || b == 0)
        return true;
    const std::int64_t difference = a > b ? a - b : b - a;
    return difference <= Tolerance;
}

} // namespace RetroManager
