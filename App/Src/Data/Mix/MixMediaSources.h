#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The media sources that mix layers can refer to (shared by layers).
class MixMediaSources : public GDItem
{
    GD_CLASS(MixMediaSources, GDItem)
    GD_CLASS_FIXED
    GD_CLASS_ICON("layers")
    GD_ALLOWED_CHILDREN(MixGameMediaSource, MixSystemMediaSource)

public:
    MixMediaSources();
    ~MixMediaSources() override;
    // The item is named "Mix Media Sources" (not the class name) in a new project.
    void OnCreated() override;
};

} // namespace RetroManager
