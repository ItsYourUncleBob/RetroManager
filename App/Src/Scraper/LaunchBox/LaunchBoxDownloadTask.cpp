#include "Scraper/LaunchBox/LaunchBoxDownloadTask.h"

namespace RetroManager
{

void LaunchBoxDownloadTask::Run()
{
    std::expected<LaunchBoxDownloader::Result, GenericData::Error> result = LaunchBoxDownloader::Download(*m_client, m_folder, m_progress.get(), m_cancel.get());
    if (result)
    {
        m_result = std::move(*result);
        m_succeeded = true;
        return;
    }
    m_cancelled = LaunchBoxDownloader::IsCancelled(result.error());
    m_error = result.error().ToString();
}

} // namespace RetroManager
