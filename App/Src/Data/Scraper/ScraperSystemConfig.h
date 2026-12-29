#pragma once

#include "Data/RetroDataBase.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// A configuration that applies to some systems (was RetroScraperSystemConfig). All configurations that cover a system apply to it.
class ScraperSystemConfig : public GDItem
{
    GD_CLASS(ScraperSystemConfig, GDItem)
    GD_CLASS_ICON("filter_list")
    GD_ALLOWED_CHILDREN(ScraperGameConfig, ScraperSystemMediaConfig)

    GD_PROPERTY_LIST(std::string, SpecificSystems)
    GD_ATTR_GROUP(SpecificSystems, "Systems")
    GD_ATTR_TOOLTIP(SpecificSystems, "The system-table ids of the systems this configuration applies to (for example snes). Empty means all systems")
    GD_ATTR_WIDGET(SpecificSystems, "RetroSystem")
    GD_PROPERTY(SystemCategory, Category, SystemCategory::All)
    GD_ATTR_GROUP(Category, "Systems")
    GD_ATTR_TOOLTIP(Category, "The kind of system this configuration is meant for (not used to filter yet)")
    GD_PROPERTY(ImageSource, MetadataSource, ImageSource::Any)
    GD_ATTR_GROUP(MetadataSource, "Metadata")
    GD_ATTR_TOOLTIP(MetadataSource, "Where Scrape Metadata takes the text of the games of these systems from. Any means the project's choice (ScraperConfig.MetadataSource); another value overrides it. When several configurations cover a system the first one that chooses a source decides")

public:
    ScraperSystemConfig();
    ~ScraperSystemConfig() override;
};

} // namespace RetroManager
