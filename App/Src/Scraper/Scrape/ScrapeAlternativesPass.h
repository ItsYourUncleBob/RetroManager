#pragma once

#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"

namespace RetroManager
{

// The last step of a run that fills slots, on the run's own thread after every worker is done: works out, for each result that makes a node, what the node's
// HasAlternatives will be, with the same rule as the icon of the Media tab (AlternativeSlotCheck) over the media cache, ScreenScraper's stored answers and
// LaunchBox's index as the run leaves them, and puts it in the result (ScrapeSlotResult::alternativesKnown, hasAlternatives). The applier then does no lookup
// on the main thread. A result that makes no node, or whose picture is local or from Pixelcade, is left as it is.
class ScrapeAlternativesPass
{
public:
    ScrapeAlternativesPass() = delete;

    // `snapshot` is the one the run was made from (the chain, the game and the system of each result come from it).
    static void Run(const ScrapeSnapshot& snapshot, ScrapeCacheAccess& cache, const LaunchBoxResolver* launchBox, ScrapeRunResult& run);
};

} // namespace RetroManager
