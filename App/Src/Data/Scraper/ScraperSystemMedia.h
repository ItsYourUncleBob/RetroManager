#pragma once

#include "Data/Scraper/ScraperMedia.h"

namespace RetroManager
{

// A scraped image of a system (was RetroScraperSystemMedia).
class ScraperSystemMedia : public ScraperMedia
{
    GD_CLASS(ScraperSystemMedia, ScraperMedia)
    GD_CLASS_DISPLAY_NAME("System Media")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(SystemImageMediaType, MediaType, SystemImageMediaType::SystemLogo)
    GD_ATTR_GROUP(MediaType, "Media")
    GD_ATTR_TOOLTIP(MediaType, "What the image shows")

public:
    ScraperSystemMedia();
    ~ScraperSystemMedia() override;
};

} // namespace RetroManager
