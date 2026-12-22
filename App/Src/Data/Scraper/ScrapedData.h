#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What was scraped: one ScraperSystem per system, each in a file of its own.
class ScrapedData : public GDItem
{
    GD_CLASS(ScrapedData, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("inventory_2")
    GD_ALLOWED_CHILDREN(ScraperSystem)

public:
    ScrapedData();
    ~ScrapedData() override;
    // The item is named "Scraped Data" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
