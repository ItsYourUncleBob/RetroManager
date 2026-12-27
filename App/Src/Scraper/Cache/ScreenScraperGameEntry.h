#pragma once

#include <vector>

#include "Scraper/Cache/CacheString.h"
#include "Scraper/Cache/QtDateTime.h"
#include "Scraper/Cache/ScreenScraperMediaEntry.h"

namespace RetroManager
{

// What one jeuInfos.php answer said about a game (the old SSGameEntry plus the game name that was its hash key).
struct ScreenScraperGameEntry
{
    // The cache key: the game name the lookup was made for.
    CacheString gameName;
    // ScreenScraper's jeuid.
    CacheString gameId;
    // The game's own systemeid from the answer (not the one queried with): needed to build media URLs. Empty means "use the system's default".
    CacheString systemeId;
    // When the answer was fetched.
    QtDateTime lastFetched;
    // True when ScreenScraper has the game; false is a confirmed miss (also worth caching).
    bool found = false;
    std::vector<ScreenScraperMediaEntry> medias;

    bool operator==(const ScreenScraperGameEntry& other) const = default;
};

} // namespace RetroManager
