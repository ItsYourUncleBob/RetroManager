#pragma once

#include "Data/Scraper/ScraperMediaConfig.h"

namespace RetroManager
{

// A static image with no game or system dependency (for example a device frame or bezel) that a mix layer can refer to; reusable
// across mixes (was RetroScraperStaticImageConfig).
class ScraperStaticImageConfig : public ScraperMediaConfig
{
    GD_CLASS(ScraperStaticImageConfig, ScraperMediaConfig)
    GD_CLASS_DISPLAY_NAME("Static Image")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(std::string, ImagePath, "")
    GD_ATTR_WIDGET(ImagePath, "File,Ext=png;jpg")
    GD_ATTR_GROUP(ImagePath, "Image")
    GD_ATTR_TOOLTIP(ImagePath, "A static image with no game/system dependency (e.g. a device frame or bezel), reusable across mixes.")

public:
    ScraperStaticImageConfig();
    ~ScraperStaticImageConfig() override;
};

} // namespace RetroManager
