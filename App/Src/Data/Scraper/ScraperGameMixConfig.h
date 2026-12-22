#pragma once

#include "Data/Mix/MixImage.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// Publishes a mix as a game's media (was RetroScraperGameMixConfig).
class ScraperGameMixConfig : public GDItem
{
    GD_CLASS(ScraperGameMixConfig, GDItem)
    GD_CLASS_DISPLAY_NAME("Game Mix Config")
    GD_CLASS_ICON("layers")
    GD_IS_LEAF

    GD_PROPERTY(std::string, OutputTag, "")
    GD_ATTR_GROUP(OutputTag, "Output")
    GD_ATTR_TOOLTIP(OutputTag, "The gamelist.xml tag / media output folder this mix's composited output publishes to. Leave empty if this mix only feeds another mix.")
    GD_REFERENCE(MixImage, Mix)
    GD_ATTR_GROUP(Mix, "Output")
    GD_ATTR_TOOLTIP(Mix, "The MixImage definition (under the project's Mixes node) this slot composites and publishes.")

public:
    ScraperGameMixConfig();
    ~ScraperGameMixConfig() override;
};

} // namespace RetroManager
