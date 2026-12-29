#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// The one table that ties the project's regions to ScreenScraper's region codes (the `region` of a name or a date) and to the language codes
// (the `langue` of a description or a genre). No instances.
class MetadataRegionTable
{
public:
    MetadataRegionTable() = delete;

    // The ScreenScraper region codes a RegionEnum stands for, best first (World: wor, ss; NorthAmerica: us, ca; Europe: eu, uk, fr, de, ...; Japan:
    // jp). Any has none.
    [[nodiscard]] static std::vector<std::string_view> CodesOf(RegionEnum region);
    // The languages spoken in a ScreenScraper region, best first (us: en; ca: en, fr; eu: en, fr, de, es, it; jp: ja). Empty for a code the table
    // does not know.
    [[nodiscard]] static std::vector<std::string_view> LanguagesOf(std::string_view regionCode);

    // The order in which names and dates are looked for: the project's regions in order, then World, North America, Europe and Japan (those not
    // in it already). Any entries are ignored.
    [[nodiscard]] static std::vector<RegionEnum> EffectiveOrder(const std::vector<RegionEnum>& priority);
    // The region codes of EffectiveOrder, flattened, each once.
    [[nodiscard]] static std::vector<std::string> RegionCodes(const std::vector<RegionEnum>& priority);
    // The languages of a description: `configured` when it has any (lower case, each once), else English followed by the languages of the
    // project's regions in order (not of the appended defaults: a project that lists no region gets English only).
    [[nodiscard]] static std::vector<std::string> DescriptionLanguages(const std::vector<RegionEnum>& priority, const std::vector<std::string>& configured);
};

} // namespace RetroManager
