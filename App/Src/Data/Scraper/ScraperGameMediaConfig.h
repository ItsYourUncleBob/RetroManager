#pragma once

#include "Data/Scraper/GameMediaSourceConfig.h"

namespace RetroManager
{

// A game media slot: what to look for, the fallbacks to try in order and where to publish the result (was
// RetroScraperGameMediaConfig). The children are the ordered fallbacks.
class ScraperGameMediaConfig : public GameMediaSourceConfig
{
    GD_CLASS(ScraperGameMediaConfig, GameMediaSourceConfig)
    GD_CLASS_DISPLAY_NAME("Game Media Config")
    GD_CLASS_ICON("crop_square")
    GD_ALLOWED_CHILDREN(ScraperGameMediaFallback, ScraperSystemMediaFallback, StaticFileFallback)

    GD_PROPERTY(std::string, OutputTag, "")
    GD_ATTR_GROUP(OutputTag, "Output")
    GD_ATTR_TOOLTIP(OutputTag, "The gamelist.xml tag / media output folder this slot publishes to. Pick a standard tag or type a custom one (e.g. control_panel). Leave empty if this slot only feeds a mix.")
    GD_PROPERTY(MediaPriority, Priority, MediaPriority::High)
    GD_ATTR_GROUP(Priority, "Output")
    GD_ATTR_TOOLTIP(Priority, "How important this media slot is. The project tree's missing-media icon is red if any High-priority slot is unresolved, yellow if any Medium, green if any Low.")

public:
    ScraperGameMediaConfig();
    ~ScraperGameMediaConfig() override;
};

} // namespace RetroManager
