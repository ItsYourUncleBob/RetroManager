#include "Scraper/LaunchBox/LaunchBoxImageIndexTask.h"

#include "Scraper/LaunchBox/LaunchBoxDownloader.h"

namespace RetroManager
{

void LaunchBoxImageIndexTask::Run()
{
    const std::filesystem::path indexFile = m_indexFile.empty() ? LaunchBoxImageIndexStore::IndexFileOf(m_folder) : m_indexFile;
    std::expected<LaunchBoxImageIndexStore::Got, GenericData::Error> got = LaunchBoxImageIndexStore::Get(m_folder, indexFile, m_progress.get(), m_cancel.get());
    if (got)
    {
        m_index = std::move(got->index);
        m_source = got->source;
        m_saveProblem = std::move(got->saveProblem);
        return;
    }
    m_cancelled = LaunchBoxDownloader::IsCancelled(got.error());
    m_error = got.error().ToString();
}

} // namespace RetroManager
