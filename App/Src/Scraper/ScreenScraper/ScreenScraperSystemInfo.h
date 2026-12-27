#pragma once

#include <string>
#include <vector>

#include "Scraper/ScreenScraper/ScreenScraperMediaEntry.h"

namespace RetroManager
{

// One system of systemesListe.php.
struct ScreenScraperSystemInfo
{
    std::string systemId;
    std::string name;
    std::vector<ScreenScraperMediaEntry> medias;
};

} // namespace RetroManager
