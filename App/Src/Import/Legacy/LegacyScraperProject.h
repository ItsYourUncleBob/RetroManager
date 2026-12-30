#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyObject.h"
#include "Import/Legacy/LegacyScrapedSystem.h"

namespace RetroManager
{

// What a `.scraperproj` file holds: the three folders, the configuration and the mixes as object trees, the scraped systems as plain values.
struct LegacyScraperProject
{
    std::string imageCacheRoot;
    std::string referenceGameLocationRoot;
    std::string outputGameLocationRoot;
    // The `RetroScraperConfig` and `MixData` children of the project (normally one each), in file order.
    std::vector<LegacyObject> configs;
    std::vector<LegacyObject> mixes;
    std::vector<LegacyScrapedSystem> systems;
};

} // namespace RetroManager
