#pragma once

#include "Data/Scraper/SystemMediaSourceConfig.h"

namespace RetroManager
{

// A system media source of a mix: a system media slot that feeds a mix.
class MixSystemMediaSource : public SystemMediaSourceConfig
{
    GD_CLASS(MixSystemMediaSource, SystemMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("Mix System Media Source")
    GD_CLASS_ICON("crop_square")
    GD_ALLOWED_CHILDREN(ScraperSystemMediaFallback, StaticFileFallback)

public:
    MixSystemMediaSource();
    ~MixSystemMediaSource() override;
};

} // namespace RetroManager
