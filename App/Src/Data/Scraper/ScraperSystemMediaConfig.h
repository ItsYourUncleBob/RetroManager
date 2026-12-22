#pragma once

#include "Data/Scraper/SystemMediaSourceConfig.h"

namespace RetroManager
{

// A system media slot with its ordered fallbacks (was RetroScraperSystemMediaConfig).
class ScraperSystemMediaConfig : public SystemMediaSourceConfig
{
    GD_CLASS(ScraperSystemMediaConfig, SystemMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("System Media Config")
    GD_CLASS_ICON("crop_square")
    GD_ALLOWED_CHILDREN(ScraperSystemMediaFallback, StaticFileFallback)

public:
    ScraperSystemMediaConfig();
    ~ScraperSystemMediaConfig() override;
};

} // namespace RetroManager
