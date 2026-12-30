#pragma once

#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Media/AlternativeSourceReader.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"

namespace RetroManager
{

// Reads the sources as a scrape's worker may: the media cache and the ScreenScraper shard through ScrapeCacheAccess (one mutex, copies), and LaunchBox's
// image index, which never changes. For the value a scrape stores in a node's HasAlternatives (ScrapeAlternativesPass).
class RunAlternativeReader : public AlternativeSourceReader
{
public:
    RunAlternativeReader(ScrapeCacheAccess& cache, const LaunchBoxResolver* launchBox) : m_cache(cache), m_launchBox(launchBox) {}

    void CacheRecords(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeRecord>& out) override;
    void ScreenScraperCrcs(const AlternativeSlotQuery& query, std::string_view typeString, std::vector<std::string>& out) override;
    void LaunchBoxImages(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out) override;

private:
    ScrapeCacheAccess& m_cache;
    const LaunchBoxResolver* m_launchBox;
};

} // namespace RetroManager
