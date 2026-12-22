#pragma once

#include "Data/Scraper/GameMediaSourceConfig.h"

namespace RetroManager
{

// A game media type tried when the slot's own media is not found (was GameMediaFallback).
class ScraperGameMediaFallback : public GameMediaSourceConfig
{
    GD_CLASS(ScraperGameMediaFallback, GameMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("Game Media Fallback")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

public:
    ScraperGameMediaFallback();
    ~ScraperGameMediaFallback() override;
};

} // namespace RetroManager
