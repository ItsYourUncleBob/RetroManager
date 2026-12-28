#pragma once

#include <filesystem>
#include <memory>
#include <vector>

#include "Data/RetroEnums.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

class RetroGame;

// The stores that "does this slot have alternatives?" reads, kept for as long as the Media panel shows them: the media cache (MediaCache.dat,
// read once), the ScreenScraper shards (read from disk when a system is first asked about) and the LaunchBox image index (when its data is in the
// scrape cache). Everything is loaded on the first question, never at construction, and only reads: no network, no write, no lock is taken (a run
// that is saving MediaCache.dat at that moment can make the read fail: then the cache counts as unknown until the next Reset).
//
// Call Reset() when a run, a selection or a local image may have changed the cache. Main thread only; nothing may be running that holds the cache
// open when a question loads it (the dialog asks while no run is going).
class MediaAvailability
{
public:
    explicit MediaAvailability(const RetroSystemTable& table) : m_table(table) {}

    // Forgets the stores and sets the scrape cache folder (empty: nothing is known) and the LaunchBox region order.
    void Reset(std::filesystem::path cacheRoot, std::vector<RegionEnum> regions = {});
    [[nodiscard]] const std::filesystem::path& CacheRoot() const { return m_root; }

    [[nodiscard]] AlternativeAvailability ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot);
    [[nodiscard]] AlternativeAvailability ForSystemSlot(const ResolvedSlots& resolved, const ResolvedSlot& slot);

    // The media cache as loaded now (loads it on the first call); null when there is no folder or it cannot be read.
    [[nodiscard]] const MediaCacheStore* Cache();
    // How many times the media cache was read from disk (tests).
    [[nodiscard]] int LoadCount() const { return m_loads; }

private:
    void EnsureLoaded();

    const RetroSystemTable& m_table;
    std::filesystem::path m_root;
    std::vector<RegionEnum> m_regions;
    bool m_loaded = false;
    int m_loads = 0;
    std::unique_ptr<MediaCacheStore> m_cache;
    std::unique_ptr<ScreenScraperCacheStore> m_shards;
    std::unique_ptr<LaunchBoxResolver> m_launchBox;
};

} // namespace RetroManager
