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

    // "Images 12 of 75 | last: Example Quest | 5 downloaded, 6 from cache, 1 not found, 0 failed | 1.2 MB | ScreenScraper: 99880 requests left today".
    [[nodiscard]] static std::string Scrape(const ScrapeProgressState::View& view);
    // "ScreenScraper cache: 12 of 40 games | 9 found, 3 not found, 0 failed | ScreenScraper: ...".
    [[nodiscard]] static std::string Fill(const ScrapeProgressState::View& view);
    // "ScreenScraper: 99880 requests left today (up to 4 at once)" or "ScreenScraper: off (reason)"; empty while not known.
    [[nodiscard]] static std::string ScreenScraper(const ScrapeProgressState::View& view);
    // The fraction done, below 0 when the total is not known yet.
    [[nodiscard]] static float ScrapeFraction(const ScrapeProgressState::View& view);
    [[nodiscard]] static float FillFraction(const ScrapeProgressState::View& view);
};

} // namespace RetroManager