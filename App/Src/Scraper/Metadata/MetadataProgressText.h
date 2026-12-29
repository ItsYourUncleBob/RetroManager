#pragma once

#include <string>

#include "Scraper/Metadata/MetadataProgress.h"

namespace RetroManager
{

// What the progress dialog says about a Scrape Metadata run, made from a copy of the progress. No instances.
class MetadataProgressText
{
public:
    MetadataProgressText() = delete;

    // "Metadata: 12 of 40 games | last: Example Quest | 9 with text, 3 nothing found, 0 failed | 25 fields found | 5 ScreenScraper requests | ScreenScraper: 49880 requests left today"
    // (games that are all the user's and games not looked at are left out of the counts until there are some; the ScreenScraper part is the status the run
    // knows, "ScreenScraper: off (reason)" without an account). Before the first game: "Starting" and the ScreenScraper part.
    [[nodiscard]] static std::string Label(const MetadataProgress::View& view);
    // The games done over the games of the run; below 0 until the run has started.
    [[nodiscard]] static float Fraction(const MetadataProgress::View& view);
};

} // namespace RetroManager
