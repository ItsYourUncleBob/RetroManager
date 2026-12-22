#pragma once

#include "Data/Mix/ImageOperation.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// An anchor-based crop. It never invents pixels: where the source is smaller than the crop on an axis, the crop is clamped to the
// source's extent on that axis.
class ImageClip : public ImageOperation
{
    GD_CLASS(ImageClip, ImageOperation)
    GD_CLASS_DISPLAY_NAME("Image Clip")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(ClipAnchor, Anchor, ClipAnchor::Center)
    GD_ATTR_GROUP(Anchor, "Clip")
    GD_ATTR_TOOLTIP(Anchor, "Which part of the source image the crop window is anchored to.")
    GD_PROPERTY(Vector2, Size, Vector2())
    GD_ATTR_GROUP(Size, "Clip")
    GD_ATTR_TOOLTIP(Size, "Crop size in pixels. 0 on an axis means keep the full source extent on that axis.")

public:
    ImageClip();
    ~ImageClip() override;
};

} // namespace RetroManager
