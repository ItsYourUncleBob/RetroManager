#pragma once

#include "Data/Scraper/SystemMediaSourceConfig.h"

namespace RetroManager
{

// A system media type tried when the slot's own media is not found (was SystemMediaFallback).
class ScraperSystemMediaFallback : public SystemMediaSourceConfig
{
    GD_CLASS(ScraperSystemMediaFallback, SystemMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("System Media Fallback")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

public:
    ScraperSystemMediaFallback();
    ~ScraperSystemMediaFallback() override;
};

} // namespace RetroManager
