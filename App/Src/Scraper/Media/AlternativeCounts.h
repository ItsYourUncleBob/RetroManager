#pragma once

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

class RetroGame;

// Why a slot may have alternatives.
struct AlternativeAvailability
{
    // At least one picture other than the one the slot shows can be offered (AlternativeCandidates): this is the rule of the icon, and it is the
    // union of the three sources below. NOT the node's flag.
    bool any = false;
    // The slot's node says so (ScraperGameMedia::HasAlternatives, set by a scrape). For information only: it can be stale, so it is not a reason.
    bool nodeFlag = false;
    // The media cache holds a picture (of a type of the slot's chain) other than the shown one. No file is looked at, so a record whose file is gone
    // can make it optimistic: the alternatives list itself skips such records.
    bool cache = false;
    // ScreenScraper's answer for the game (the shard of the system) lists a media of a type of the chain that is not the shown picture and not
    // in the cache already, and the type's source setting asks ScreenScraper.
    bool screenScraper = false;
    // LaunchBox's image index has such an image (and the source setting asks LaunchBox).
    bool launchBox = false;
};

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
