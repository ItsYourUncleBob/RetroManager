#pragma once

#include "Data/Scraper/GameMediaSourceConfig.h"

namespace RetroManager
{

// A game media source of a mix: a slot like ScraperGameMediaConfig that feeds a mix instead of publishing (it has no output tag).
// Lives under MixMediaSources, or embedded in a MixLayer.
class MixGameMediaSource : public GameMediaSourceConfig
{
    GD_CLASS(MixGameMediaSource, GameMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("Mix Game Media Source")
    GD_CLASS_ICON("crop_square")
    GD_ALLOWED_CHILDREN(ScraperGameMediaFallback, ScraperSystemMediaFallback, StaticFileFallback)

public:
    MixGameMediaSource();
    ~MixGameMediaSource() override;
};

} // namespace RetroManager
