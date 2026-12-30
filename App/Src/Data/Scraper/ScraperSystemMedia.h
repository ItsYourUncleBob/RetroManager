#pragma once

#include "Data/Scraper/ScraperMedia.h"

namespace RetroManager
{

// A scraped image of a system (was RetroScraperSystemMedia).
class ScraperSystemMedia : public ScraperMedia
{
    GD_CLASS(ScraperSystemMedia, ScraperMedia)
    GD_NAME_READ_ONLY
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(SystemImageMediaType, MediaType, SystemImageMediaType::SystemLogo)
    GD_ATTR_READONLY(MediaType)
    GD_ATTR_GROUP(MediaType, "Media")
    GD_ATTR_TOOLTIP(MediaType, "What the image shows")

public:
    ScraperSystemMedia();
    ~ScraperSystemMedia() override;
};

} // namespace RetroManager
