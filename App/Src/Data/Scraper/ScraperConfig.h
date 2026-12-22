#pragma once

#include "Data/RetroDataBase.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// The scraper configuration of the project (was RetroScraperConfig): global preferences and the per-system configurations.
class ScraperConfig : public GDItem
{
    GD_CLASS(ScraperConfig, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("settings")
    GD_ALLOWED_CHILDREN(ScraperSystemConfig)

    GD_PROPERTY_LIST(RegionEnum, RegionPriority)
    GD_ATTR_GROUP(RegionPriority, "Scraping")
    GD_ATTR_TOOLTIP(RegionPriority, "The regions to prefer, first is best. Any is not meaningful as an entry")
    GD_PROPERTY(ImageSource, DefaultSource, ImageSource::Any)
    GD_ATTR_GROUP(DefaultSource, "Scraping")
    GD_ATTR_TOOLTIP(DefaultSource, "The source media candidates come from when a slot does not choose one")
    GD_PROPERTY(std::int32_t, ScreenScraperCacheRefreshDays, 7)
    GD_ATTR_GROUP(ScreenScraperCacheRefreshDays, "Scraping")
    GD_ATTR_TOOLTIP(ScreenScraperCacheRefreshDays, "How many days before a locally cached ScreenScraper game media catalog is re-fetched by the \"Update ScreenScraper Cache\" command, to pick up newly added artwork. This does NOT affect scraping: a cached catalog is always used for matching regardless of its age.")
    GD_PROPERTY(std::string, PixelcadeMarqueesPath, "")
    GD_ATTR_WIDGET(PixelcadeMarqueesPath, "Folder")
    GD_ATTR_GROUP(PixelcadeMarqueesPath, "Pixelcade")
    GD_ATTR_TOOLTIP(PixelcadeMarqueesPath, "A local folder of Pixelcade marquee images named <pixelcadeId>-<rom>.jpg or .png, used by the Pixelcade media source")

public:
    ScraperConfig();
    ~ScraperConfig() override;
    // The item is named "Scraper Config" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
