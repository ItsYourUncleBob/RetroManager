#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What to scrape and publish for each game of the covered systems: media slots and mixes (was RetroScraperGameConfig).
class ScraperGameConfig : public GDItem
{
    GD_CLASS(ScraperGameConfig, GDItem)
    GD_CLASS_DISPLAY_NAME("Game Config")
    GD_CLASS_ICON("filter_list")
    GD_ALLOWED_CHILDREN(ScraperGameMediaConfig, ScraperGameMixConfig)

public:
    ScraperGameConfig();
    ~ScraperGameConfig() override;
};

} // namespace RetroManager
