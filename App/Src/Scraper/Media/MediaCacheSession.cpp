#include "Scraper/Media/MediaCacheSession.h"

namespace RetroManager
{

using GenericData::Error;

MediaCacheSession::MediaCacheSession(std::filesystem::path root, ScrapeCacheLock lock)
    : m_root(std::move(root)), m_lock(std::move(lock)), m_store(m_root), m_shards(m_root),
      m_access(m_root, m_store, m_shards, ScrapeCacheAccess::Settings{1000000, 3600})
{
}

std::expected<std::unique_ptr<MediaCacheSession>, Error> MediaCacheSession::Open(const std::filesystem::path& cacheRoot)
{
    std::error_code ec;
    if (cacheRoot.empty() || !std::filesystem::is_directory(cacheRoot, ec))
        return std::unexpected(Error("The scrape cache folder does not exist", cacheRoot));
    auto lock = ScrapeCacheLock::Acquire(cacheRoot);
    if (!lock)
        return std::unexpected(lock.error());
    std::unique_ptr<MediaCacheSession> session(new MediaCacheSession(cacheRoot, std::move(*lock)));
    if (auto loaded = session->m_store.Load(); !loaded)
        return std::unexpected(loaded.error());
    return session;
}

const MediaRecord* MediaCacheSession::Find(const MediaRecord& record) const
{
    const std::vector<const MediaRecord*> candidates = record.isSystemMedia ? m_store.RecordsForSystemAndType(record.platform, record.systemMediaType)
                                                                            : m_store.RecordsForGameAndType(record.platform, record.gameName.text, record.mediaType);
    for (const MediaRecord* candidate : candidates)
        if (candidate->storageLocation.text == record.storageLocation.text && candidate->isSystemMedia == record.isSystemMedia)
            return candidate;
    return nullptr;
}

bool MediaCacheSession::Pin(const MediaRecord& stored, std::int32_t slotType)
{
    const bool pinned = stored.isSystemMedia ? m_store.SetSystemPreferredForSlot(stored.id, slotType, true) : m_store.SetPreferredForSlot(stored.id, slotType, true);
    if (pinned)
        m_store.MarkDirty();
    return pinned;
}

std::expected<void, Error> MediaCacheSession::Save()
{
    return m_access.SaveAll();
}

} // namespace RetroManager
