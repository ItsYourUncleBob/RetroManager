#include "Scraper/LaunchBox/LaunchBoxRegions.h"

#include <algorithm>

namespace RetroManager
{

namespace
{

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) { return (x >= 'A' && x <= 'Z' ? x + 32 : x) == (y >= 'A' && y <= 'Z' ? y + 32 : y); });
}

} // namespace

bool LaunchBoxRegions::Matches(RegionEnum region, std::string_view rawRegion)
{
    switch (region)
    {
        case RegionEnum::World:
            return rawRegion.empty() || EqualsIgnoreCase(rawRegion, "World");
        case RegionEnum::Any:
            return rawRegion.empty();
        case RegionEnum::NorthAmerica:
            return EqualsIgnoreCase(rawRegion, "North America") || EqualsIgnoreCase(rawRegion, "United States") || EqualsIgnoreCase(rawRegion, "Canada");
        case RegionEnum::Europe:
            return EqualsIgnoreCase(rawRegion, "Europe");
        case RegionEnum::Japan:
            return EqualsIgnoreCase(rawRegion, "Japan");
    }
    return false;
}

std::vector<RegionEnum> LaunchBoxRegions::EffectiveOrder(const std::vector<RegionEnum>& configured)
{
    std::vector<RegionEnum> order = configured;
    for (const RegionEnum fallback : {RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::Japan, RegionEnum::World})
    {
        if (std::ranges::find(order, fallback) == order.end())
            order.push_back(fallback);
    }
    return order;
}

} // namespace RetroManager
