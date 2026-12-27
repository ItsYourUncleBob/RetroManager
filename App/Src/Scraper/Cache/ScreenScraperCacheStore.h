#pragma once

#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Scraper/Cache/ScreenScraperShard.h"

namespace RetroManager
{

// <cache root>/ScreenScraperCache/: one ScreenScraperShard per system, loaded the first time it is asked for (the old
// ScreenScraperCacheStore). Shards are named by system id. Not thread safe. Take a ScrapeCacheLock before changing a cache.
class ScreenScraperCacheStore
{
public:
    explicit ScreenScraperCacheStore(std::filesystem::path cacheRoot);

    const std::filesystem::path& CacheRoot() const { return m_cacheRoot; }
    // The shard of a system, loaded on first use (a missing file is an empty shard). The pointer stays valid for the life of the store.
    // An error when the file cannot be read; asking again returns the same error and the shard refuses to save.
    [[nodiscard]] std::expected<ScreenScraperShard*, GenericData::Error> Shard(std::string_view systemId);
    // The shards that were loaded and changed.
    bool IsAnyDirty() const;
    // Saves every changed shard; stops at the first error and returns it.
    [[nodiscard]] std::expected<void, GenericData::Error> SaveDirtyShards();

    // The system ids that have a file in the folder, sorted.
    [[nodiscard]] std::vector<std::string> SystemIdsOnDisk() const;

private:
    std::filesystem::path m_cacheRoot;
    std::map<std::string, std::unique_ptr<ScreenScraperShard>> m_shards;
};

} // namespace RetroManager
