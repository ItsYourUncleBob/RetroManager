#pragma once

#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScraperMedia.h"

namespace RetroManager
{

// A scraped image of one game (was RetroScraperGameMedia).
class ScraperGameMedia : public ScraperMedia
{
    GD_CLASS(ScraperGameMedia, ScraperMedia)
    GD_NAME_READ_ONLY
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(GameImageMediaType, MediaType, GameImageMediaType::BoxFront)
    GD_ATTR_READONLY(MediaType)
    GD_ATTR_GROUP(MediaType, "Media")
    GD_ATTR_TOOLTIP(MediaType, "What the image shows")
    GD_REFERENCE(GameMediaSourceConfig, ConfigRef)
    GD_ATTR_READONLY(ConfigRef)
    GD_ATTR_GROUP(ConfigRef, "Media")
    GD_ATTR_TOOLTIP(ConfigRef, "The media slot (a game media config or a mix game media source) this record is the resolved media for. Set by the scraper, not by hand.")
    GD_PROPERTY(bool, Locked, false)
    GD_ATTR_GROUP(Locked, "Media")
    GD_ATTR_TOOLTIP(Locked, "Set automatically when this image was directly chosen by the user (Select / Select and Make Preferred / Use Local Image). A locked record is never touched by scraping or Re-evaluate Best Matches.")
    GD_PROPERTY(bool, HasAlternatives, false)
    GD_ATTR_READONLY(HasAlternatives)
    GD_ATTR_GROUP(HasAlternatives, "Media")
    GD_ATTR_TOOLTIP(HasAlternatives, "True when another picture could be offered for this slot (one in the media cache, or one ScreenScraper's stored answer or LaunchBox's index lists), as of the last scrape of this slot. Set by the scraper, not by hand. The Media tab's alternatives icon applies the same rule afresh and does not read this value.")

public:
    ScraperGameMedia();
    ~ScraperGameMedia() override;
};

} // namespace RetroManager
