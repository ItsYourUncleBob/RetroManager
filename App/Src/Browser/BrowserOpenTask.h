#pragma once

#include <expected>
#include <filesystem>
#include <memory>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

// Opens a disk image on a worker (reads the partition table and the file system's superblock), so that a slow disk or a network share
// does not stop the window.
class BrowserOpenTask : public GenericData::GDWorkerTask
{
public:
    explicit BrowserOpenTask(std::filesystem::path imagePath);

    void Run() override;

    // After delivery: the image, or why it cannot be opened. Take the image out once.
    std::expected<std::shared_ptr<const DiskImage>, GenericData::Error>& Result() { return m_result; }

private:
    std::filesystem::path m_path;
    std::expected<std::shared_ptr<const DiskImage>, GenericData::Error> m_result = std::unexpected(GenericData::Error("not opened"));
};

} // namespace RetroManager
