#pragma once

#include "Data/Mix/MixCanvas.h"

namespace RetroManager
{

// An alternative layout of a MixImage, tried in order when the primary layout cannot be resolved for a game.
class MixImageFallback : public MixCanvas
{
    GD_CLASS(MixImageFallback, MixCanvas)
    GD_CLASS_DISPLAY_NAME("Mix Image Fallback")
    GD_CLASS_ICON("layers")
    GD_ALLOWED_CHILDREN(MixLayer)

public:
    MixImageFallback();
    ~MixImageFallback() override;
};

} // namespace RetroManager
