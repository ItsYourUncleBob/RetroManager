#pragma once

#include "Data/RetroDataBase.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// A configuration that applies to some systems (was RetroScraperSystemConfig). All configurations that cover a system apply to it.
class ScraperSystemConfig : public GDItem
{
    GD_CLASS(ScraperSystemConfig, GDItem)
    GD_CLASS_DISPLAY_NAME("System Config")
    GD_CLASS_ICON("filter_list")
    GD_ALLOWED_CHILDREN(ScraperGameConfig, ScraperSystemMediaConfig)

    GD_PROPERTY_LIST(std::string, SpecificSystems)
    GD_ATTR_GROUP(SpecificSystems, "Systems")
    GD_ATTR_TOOLTIP(SpecificSystems, "The system-table ids of the systems this configuration applies to (for example snes). Empty means all systems")
    GD_ATTR_WIDGET(SpecificSystems, "RetroSystem")
    GD_PROPERTY(SystemCategory, Category, SystemCategory::All)
    GD_ATTR_GROUP(Category, "Systems")
    GD_ATTR_TOOLTIP(Category, "The kind of system this configuration is meant for (not used to filter yet)")

public:
    ScraperSystemConfig();
    ~ScraperSystemConfig() override;
};

} // namespace RetroManager
