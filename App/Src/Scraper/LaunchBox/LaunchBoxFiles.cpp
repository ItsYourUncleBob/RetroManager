#include "Scraper/LaunchBox/LaunchBoxFiles.h"

namespace RetroManager
{

LaunchBoxFiles::Stamp LaunchBoxFiles::StampOf(const std::filesystem::path& folder)
{
    Stamp stamp;
    std::error_code ec;
    const std::filesystem::path metadata = folder / MetadataFile;
    const std::filesystem::path files = folder / FilesFile;
    const std::uintmax_t metadataSize = std::filesystem::file_size(metadata, ec);
    if (!ec)
    {
        stamp.metadataSize = metadataSize;
        stamp.metadataTime = std::filesystem::last_write_time(metadata, ec).time_since_epoch().count();
    }
    const std::uintmax_t filesSize = std::filesystem::file_size(files, ec);
    if (!ec)
    {
        stamp.filesSize = filesSize;
        stamp.filesTime = std::filesystem::last_write_time(files, ec).time_since_epoch().count();
    }
    return stamp;
}

LaunchBoxFiles::Status LaunchBoxFiles::StatusOf(const std::filesystem::path& folder)
{
    Status status;
    std::error_code ec;
    const std::filesystem::path metadata = folder / MetadataFile;
    const std::uintmax_t size = std::filesystem::file_size(metadata, ec);
    if (ec || size == 0)
        return status;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(metadata, ec);
    if (ec)
        return status;
    status.usable = true;
    status.metadataSize = size;
    status.date = std::chrono::clock_cast<std::chrono::system_clock>(time);
    return status;
}

} // namespace RetroManager
