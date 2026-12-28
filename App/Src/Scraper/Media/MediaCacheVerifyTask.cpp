#include "Scraper/Media/MediaCacheVerifyTask.h"

namespace RetroManager
{

MediaCacheVerifyTask::MediaCacheVerifyTask(std::filesystem::path cacheRoot, const RetroSystemTable& table, std::shared_ptr<std::atomic<bool>> cancel)
    : m_cacheRoot(std::move(cacheRoot)), m_table(table), m_cancel(std::move(cancel))
{
}

void MediaCacheVerifyTask::Run()
{
    m_result = MediaCacheVerifier::Verify(m_cacheRoot, m_table, *m_cancel);
}

} // namespace RetroManager
