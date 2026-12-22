#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The mixes: composited images, static images they can use and the media sources of mix layers.
class MixData : public GDItem
{
    GD_CLASS(MixData, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("palette")
    GD_ALLOWED_CHILDREN(MixImage, ScraperStaticImageConfig, MixMediaSources)

public:
    MixData();
    ~MixData() override;
    // The item is named "Mixes" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
