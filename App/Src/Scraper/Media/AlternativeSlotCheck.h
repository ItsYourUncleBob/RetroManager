#pragma once

#include "Scraper/Media/AlternativeAvailability.h"
#include "Scraper/Media/AlternativeSlotQuery.h"
#include "Scraper/Media/AlternativeSourceReader.h"

namespace RetroManager
{

class LaunchBoxResolver;

// The one rule of "does this game slot have alternatives?": the pictures the cache holds, the pictures ScreenScraper's stored answer lists for the
// types of the chain (when a type's source setting asks ScreenScraper) and the images LaunchBox's index has (when it asks LaunchBox), each counted
// once by AlternativeCandidates, leaving out the picture the slot shows. The icon of a cell (AlternativeCounts) and the value a scrape stores
// (ScrapeAlternativesPass) both call this, with a reader for the thread they run on, so they cannot drift apart.
class AlternativeSlotCheck
{
public:
    AlternativeSlotCheck() = delete;

    // `nodeFlag` of the result is left false.
    [[nodiscard]] static AlternativeAvailability Evaluate(const AlternativeSlotQuery& query, AlternativeSourceReader& reader);

    // What LaunchBox's index offers for the game and type of the query (every image of the kind), appended to `out`; for the readers. Nothing when
    // `launchBox` is null or the query has no platform names.
    static void LaunchBoxOffers(const LaunchBoxResolver* launchBox, const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out);
};

} // namespace RetroManager
