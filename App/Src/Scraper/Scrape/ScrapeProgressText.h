#pragma once

#include <string>

#include "Scraper/Scrape/ScrapeProgressState.h"

namespace RetroManager
{

// What the progress dialog says about a scrape or a cache fill, made from a copy of the progress state. No instances.
class ScrapeProgressText
{
public:
    ScrapeProgressText() = delete;

    // "Images 12 of 75 | last: Example Quest | 5 downloaded, 6 from cache, 1 not found, 0 failed | 1.2 MB | ScreenScraper: 3 of 6 threads busy (peak 4), 120 requests, 49880 left today | 4 workers"
    // (the workers: the slot workers the scrape started, shown once they are known).
    [[nodiscard]] static std::string Scrape(const ScrapeProgressState::View& view);
    // "ScreenScraper cache: 12 of 40 games | 9 found, 3 not found, 0 failed | ScreenScraper: ...".
    [[nodiscard]] static std::string Fill(const ScrapeProgressState::View& view);
    // While the run is on (the live numbers are known): "ScreenScraper: 3 of 6 threads busy (peak 4), 120 requests, 49880 left today"; the last
    // part is left out without a daily limit, and a user cap below the account's limit gives "of 3 threads busy (peak 3, account allows 6)".
    // Before the live numbers: "ScreenScraper: 99880 requests left today" (or "on"). Off: "ScreenScraper: off (reason)". Empty while not
    // known. Numbers are plain (the project has no thousands separator helper).
    [[nodiscard]] static std::string ScreenScraper(const ScrapeProgressState::View& view);
    // What a finished run says (the report, the Output panel): "ScreenScraper: on (account allows 6 threads; at most 4 were busy at once; 120
    // requests made; 60 requests a minute allowed; 49880 requests left today)"; the parts that are not known are left out; off as above.
    [[nodiscard]] static std::string ScreenScraperSummary(const ScrapeScreenScraperStatus& status);
    // The fraction done, below 0 when the total is not known yet.
    [[nodiscard]] static float ScrapeFraction(const ScrapeProgressState::View& view);
    [[nodiscard]] static float FillFraction(const ScrapeProgressState::View& view);
};

} // namespace RetroManager