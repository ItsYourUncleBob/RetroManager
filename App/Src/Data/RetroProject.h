#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The root of a RetroManager project (plan 5.1). A new project arrives with its fixed containers (GD_CLASS_FIXED, created by the
// library): GamesData (GamesConfig, RetroSystems), ScraperData (ScraperConfig, ScrapedData, MixData with MixMediaSources) and
// Destinations.
class RetroProject : public GDProject
{
    GD_CLASS(RetroProject, GDProject)
    GD_CLASS_DISPLAY_NAME("Retro Project")
    GD_CLASS_ICON("inventory_2")
    GD_ALLOWED_CHILDREN(GamesData, ScraperData, Destinations)

    GD_PROPERTY(std::string, ProjectName, "")
    GD_ATTR_GROUP(ProjectName, "Project")
    GD_ATTR_TOOLTIP(ProjectName, "The name of this game collection")
    GD_PROPERTY(std::string, ScrapeCacheRoot, "")
    GD_ATTR_WIDGET(ScrapeCacheRoot, "Folder")
    GD_ATTR_GROUP(ScrapeCacheRoot, "Project")
    GD_ATTR_TOOLTIP(ScrapeCacheRoot, "Folder of the scrape cache, shared between projects: downloaded images and the cache files live below it")

public:
    RetroProject();
    ~RetroProject() override;
};

} // namespace RetroManager
