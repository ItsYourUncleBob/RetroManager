#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The root of a RetroManager project (plan 5.1). A new project arrives with its fixed containers: GamesData, ScraperData and
// Destinations, each with the parts of RetroCreateCompleters.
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

    // A project made through GDRegistry (File > New, tests) is given its fixed containers here: the library runs create
    // completers only for items added under a parent, never for a root.
    void OnCreated() override;
};

} // namespace RetroManager
