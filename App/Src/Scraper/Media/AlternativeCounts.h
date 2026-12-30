#pragma once

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/AlternativeAvailability.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

class RetroGame;

// "Does this slot have alternatives?" without any network, cheap enough for every visible cell: the pictures in the media cache,
// the ScreenScraper shard of the game (read from disk once per system, then memory), the LaunchBox image index (memory). Nothing is written and
// nothing is downloaded. Any source that is null is left out.
//
// Threading: MAIN THREAD, and while no run is changing the stores it reads (the same rule as AlternativesCollector). Not thread safe: the shard
// store loads lazily.
class AlternativeCounts
{
public:
    AlternativeCounts(const RetroSystemTable& table, const MediaCacheStore* cache, ScreenScraperCacheStore* shards, const LaunchBoxResolver* launchBox)
        : m_table(table), m_cache(cache), m_shards(shards), m_launchBox(launchBox)
    {
    }

    [[nodiscard]] AlternativeAvailability ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot);
    // A system slot: only the media cache can tell (neither ScreenScraper's answers about systems nor LaunchBox are kept).
    [[nodiscard]] AlternativeAvailability ForSystemSlot(const ResolvedSlots& resolved, const ResolvedSlot& slot);

private:
    const RetroSystemTable& m_table;
    const MediaCacheStore* m_cache;
    ScreenScraperCacheStore* m_shards;
    const LaunchBoxResolver* m_launchBox;
};

} // namespace RetroManager
