#pragma once

#include "Data/Games/RetroSystem.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What was scraped for one system (was RetroScraperSystem), stored in a file of its own. It refers to its RetroSystem, which
// holds the system id.
class ScraperSystem : public GDItem
{
    GD_CLASS(ScraperSystem, GDItem)
    GD_NAME_READ_ONLY
    GD_CLASS_ICON("system")
    GD_OWN_FILE("Scraped/{Name}.scrapersystem.json")
    GD_ALLOWED_CHILDREN(ScraperGame, ScraperSystemMedia)

    GD_REFERENCE(RetroSystem, System)
    GD_ATTR_READONLY(System)
    GD_ATTR_GROUP(System, "System")
    GD_ATTR_TOOLTIP(System, "The system of the project this scraped data belongs to")

public:
    ScraperSystem();
    ~ScraperSystem() override;
};

} // namespace RetroManager
