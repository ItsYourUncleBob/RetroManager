#include "Scraper/Metadata/MetadataPreferences.h"

#include "Scraper/Metadata/MetadataRegionTable.h"

namespace RetroManager
{

MetadataPreferences MetadataPreferences::From(const std::vector<RegionEnum>& regionPriority, const std::vector<std::string>& configuredLanguages)
{
    MetadataPreferences preferences;
    preferences.regionCodes = MetadataRegionTable::RegionCodes(regionPriority);
    preferences.languages = MetadataRegionTable::DescriptionLanguages(regionPriority, configuredLanguages);
    return preferences;
}

} // namespace RetroManager
