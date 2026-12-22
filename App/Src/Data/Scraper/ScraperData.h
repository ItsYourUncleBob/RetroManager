#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The scraper side of a project: its configuration, what was scraped and the mixes.
class ScraperData : public GDItem
{
    GD_CLASS(ScraperData, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("search")
    GD_ALLOWED_CHILDREN(ScraperConfig, ScrapedData, MixData)

public:
    ScraperData();
    ~ScraperData() override;
    // The item is named "Scraper" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
