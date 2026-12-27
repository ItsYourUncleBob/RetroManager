#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>

#include "Error.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"

namespace RetroManager
{

// One short change of the scrape cache from the main thread: takes the cache lock, loads MediaCache.dat from disk, lets the caller add, copy and pin
// records, and saves atomically. Used by the media selection and the local-media classes. While a session is open nothing else (a scrape run, a
// second program) can change the cache: Open fails with the "in use" error then. Not thread safe; keep it short (no network).
class MediaCacheSession
{
public:
    // An Error when the folder does not exist, the cache is in use, or MediaCache.dat cannot be read (the file is then left alone).
    [[nodiscard]] static std::expected<std::unique_ptr<MediaCacheSession>, GenericData::Error> Open(const std::filesystem::path& cacheRoot);

    const std::filesystem::path& Root() const { return m_root; }
    MediaCacheStore& Store() { return m_store; }
    // Reserving names, writing files and adding records (the copy of a cross-game file).
    ScrapeCacheAccess& Access() { return m_access; }

    // The store's own record that is the same as `record`: same platform, game and type (or system type) and storage location. Null when none.
    [[nodiscard]] const MediaRecord* Find(const MediaRecord& record) const;
    // Pins the stored record for the slot of `slotType` (the media type of the slot's own primary definition) and clears the slot from the other
    // records of the game (or system). False when the record is not in the store.
    bool Pin(const MediaRecord& stored, std::int32_t slotType);
    // Saves what changed (atomically); the lock is released when the session is destroyed.
    [[nodiscard]] std::expected<void, GenericData::Error> Save();

    MediaCacheSession(const MediaCacheSession&) = delete;
    MediaCacheSession& operator=(const MediaCacheSession&) = delete;

private:
    MediaCacheSession(std::filesystem::path root, ScrapeCacheLock lock);

    std::filesystem::path m_root;
    ScrapeCacheLock m_lock;
    MediaCacheStore m_store;
    ScreenScraperCacheStore m_shards;
    ScrapeCacheAccess m_access;
};

} // namespace RetroManager
