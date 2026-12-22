#pragma once

#include "Data/Scraper/MediaFallback.h"

namespace RetroManager
{

// A static image with no game or system dependency, used as a last-resort candidate.
class StaticFileFallback : public MediaFallback
{
    GD_CLASS(StaticFileFallback, MediaFallback)
    GD_CLASS_DISPLAY_NAME("Static File Fallback")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(std::string, MediaFile, "")
    GD_ATTR_WIDGET(MediaFile, "File,Ext=png;jpg")
    GD_ATTR_GROUP(MediaFile, "Candidate")
    GD_ATTR_TOOLTIP(MediaFile, "A static image with no game/system dependency, used as a last-resort fallback candidate.")

public:
    StaticFileFallback();
    ~StaticFileFallback() override;
};

} // namespace RetroManager
