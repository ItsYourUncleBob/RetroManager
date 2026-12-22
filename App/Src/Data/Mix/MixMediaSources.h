#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The media sources that mix layers can refer to (shared by layers).
class MixMediaSources : public GDItem
{
    GD_CLASS(MixMediaSources, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_DISPLAY_NAME("Mix Media Sources")
    GD_CLASS_ICON("layers")
    GD_ALLOWED_CHILDREN(MixGameMediaSource, MixSystemMediaSource)

public:
    MixMediaSources();
    ~MixMediaSources() override;
};

} // namespace RetroManager
