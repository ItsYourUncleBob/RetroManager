#pragma once

#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// How the region vocabulary of the scraper meets the <Region> texts of LaunchBox (ported from the old LaunchBoxRegionMatches).
class LaunchBoxRegions
{
public:
    LaunchBoxRegions() = delete;

    // True when a raw LaunchBox <Region> text (empty when the record has none) satisfies the region (ASCII case ignored):
    // - World: no region at all, or "World" (LaunchBox writes its region-free art both ways);
    // - Any: no region at all, and not "World" (World above covers that);
    // - NorthAmerica: "North America", "United States" or "Canada";
    // - Europe: "Europe"; Japan: "Japan".
    [[nodiscard]] static bool Matches(RegionEnum region, std::string_view rawRegion);

    // The order the old scraper searched in: the given order, then North America, Europe, Japan and World for those not in it.
    [[nodiscard]] static std::vector<RegionEnum> EffectiveOrder(const std::vector<RegionEnum>& configured);
};

} // namespace RetroManager
