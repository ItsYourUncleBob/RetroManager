#pragma once

#include "Data/Mix/MixCanvas.h"

namespace RetroManager
{

// A composited image: layers drawn on a canvas. When one of its layers cannot be resolved for a game, the first fully resolved
// MixImageFallback is used instead.
class MixImage : public MixCanvas
{
    GD_CLASS(MixImage, MixCanvas)
    GD_CLASS_DISPLAY_NAME("Mix Image")
    GD_CLASS_ICON("mix_image")
    GD_ALLOWED_CHILDREN(MixLayer, MixImageFallback)

public:
    MixImage();
    ~MixImage() override;
};

} // namespace RetroManager
