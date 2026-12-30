#pragma once

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/AlternativeSourceReader.h"

namespace RetroManager
{

// Reads the sources straight from the stores, for the icon of a cell: the media cache, the ScreenScraper shard of the system and LaunchBox's image
// index. MAIN THREAD, while no run is changing the stores (the same rule as AlternativesCollector); the shard store loads lazily. A source that is
// null is left out.
class StoreAlternativeReader : public AlternativeSourceReader
{
public:
    StoreAlternativeReader(const MediaCacheStore* cache, ScreenScraperCacheStore* shards, const LaunchBoxResolver* launchBox)
        : m_cache(cache), m_shards(shards), m_launchBox(launchBox)
    {
    }

    void CacheRecords(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeRecord>& out) override;
    void ScreenScraperCrcs(const AlternativeSlotQuery& query, std::string_view typeString, std::vector<std::string>& out) override;
    void LaunchBoxImages(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out) override;

private:
    const MediaCacheStore* m_cache;
    ScreenScraperCacheStore* m_shards;
    const LaunchBoxResolver* m_launchBox;
};

} // namespace RetroManager
