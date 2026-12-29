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
    GD_PROPERTY(ImageSource, MetadataSource, ImageSource::Any)
    GD_ATTR_GROUP(MetadataSource, "Metadata")
    GD_ATTR_TOOLTIP(MetadataSource, "Where the text of a game (description, rating, release date, developer, publisher, genre, players, family) comes from when Scrape Metadata runs. Any is ScreenScraper first, then LaunchBox for what ScreenScraper left empty; a First value lets the second source fill only what the first left empty; an Only value never asks the other. A system configuration can choose another source for its systems")
    GD_PROPERTY(bool, ScrapeGameNames, false)
    GD_ATTR_GROUP(ScrapeGameNames, "Metadata")
    GD_ATTR_TOOLTIP(ScrapeGameNames, "Let Scrape Metadata replace a game's name with the source's (the sources' names carry no region or revision tags). Off by default: the name is what the tree shows and the top lists matched. A name you typed is never replaced")
    GD_PROPERTY_LIST(std::string, MetadataLanguages)
    GD_ATTR_GROUP(MetadataLanguages, "Metadata")
    GD_ATTR_TOOLTIP(MetadataLanguages, "Language codes of the description, best first (for example en, fr). Empty: English, then the language of the first region of the region priority that has a text, then any")
    GD_PROPERTY(std::string, PixelcadeMarqueesPath, "")
    GD_ATTR_WIDGET(PixelcadeMarqueesPath, "Folder")
    GD_ATTR_GROUP(PixelcadeMarqueesPath, "Pixelcade")
    GD_ATTR_TOOLTIP(PixelcadeMarqueesPath, "A local folder of Pixelcade marquee images named <pixelcadeId>-<rom>.jpg or .png, used by the Pixelcade media source")
    GD_PROPERTY(std::int32_t, MaxVideoOrManualMegabytes, 200)
    GD_ATTR_GROUP(MaxVideoOrManualMegabytes, "Videos and manuals")
    GD_ATTR_TOOLTIP(MaxVideoOrManualMegabytes, "The largest single video or manual file a scrape downloads, in megabytes. A larger file is skipped (the report says which) and its slot stays empty. 0 means no limit. Only ScreenScraper supplies videos and manuals; videos are often tens of megabytes, so a whole system can take a long time and a lot of disk space")

public:
    ScraperConfig();
    ~ScraperConfig() override;
    // The item is named "Scraper Config" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
