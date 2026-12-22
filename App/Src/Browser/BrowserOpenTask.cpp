#include "Browser/BrowserOpenTask.h"

namespace RetroManager
{

BrowserOpenTask::BrowserOpenTask(std::filesystem::path imagePath) : m_path(std::move(imagePath)) {}

void BrowserOpenTask::Run()
{
    std::expected<std::unique_ptr<DiskImage>, GenericData::Error> image = DiskImage::Open(m_path);
    if (!image)
        m_result = std::unexpected(image.error());
    else
        m_result = std::shared_ptr<const DiskImage>(std::move(*image));
}

} // namespace RetroManager
