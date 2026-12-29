#pragma once

#include <string>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// What chooses between the values of one source that has several: the ScreenScraper region codes in the order names and dates are looked for,
// and the language codes in the order descriptions and genres are looked for. A value of a region or language that is in neither list is used
// only when nothing in the lists has one.
struct MetadataPreferences
{
    std::vector<std::string> regionCodes;
    std::vector<std::string> languages;

    // From the project's RegionPriority and ScraperConfig.MetadataLanguages (MetadataRegionTable has the rules).
    [[nodiscard]] static MetadataPreferences From(const std::vector<RegionEnum>& regionPriority, const std::vector<std::string>& configuredLanguages);
};

} // namespace RetroManager
