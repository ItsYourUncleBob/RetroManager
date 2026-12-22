#pragma once

#include "Data/Mix/ImageOperation.h"
#include "Data/RetroEnums.h"

namespace RetroManager
{

// A resize with either a uniform (aspect-preserving) fit or a single-axis stretch. Target and Scale follow a 0 = unused
// convention; at most one of the two may be set per axis.
class ImageResize : public ImageOperation
{
    GD_CLASS(ImageResize, ImageOperation)
    GD_CLASS_DISPLAY_NAME("Image Resize")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(ResizeMethod, Method, ResizeMethod::Uniform)
    GD_ATTR_GROUP(Method, "Resize")
    GD_ATTR_TOOLTIP(Method, "Uniform preserves the aspect ratio; Horizontal and Vertical stretch only that axis.")
    GD_PROPERTY(std::int32_t, TargetWidth, 0)
    GD_ATTR_GROUP(TargetWidth, "Resize")
    GD_ATTR_TOOLTIP(TargetWidth, "Target width in pixels. 0 = unused. At most one of TargetWidth/ScaleWidth may be set.")
    GD_PROPERTY(std::int32_t, TargetHeight, 0)
    GD_ATTR_GROUP(TargetHeight, "Resize")
    GD_ATTR_TOOLTIP(TargetHeight, "Target height in pixels. 0 = unused. At most one of TargetHeight/ScaleHeight may be set.")
    GD_PROPERTY(float, ScaleWidth, 0.0f)
    GD_ATTR_GROUP(ScaleWidth, "Resize")
    GD_ATTR_TOOLTIP(ScaleWidth, "Scale factor to apply to width. 0 = unused. At most one of TargetWidth/ScaleWidth may be set.")
    GD_PROPERTY(float, ScaleHeight, 0.0f)
    GD_ATTR_GROUP(ScaleHeight, "Resize")
    GD_ATTR_TOOLTIP(ScaleHeight, "Scale factor to apply to height. 0 = unused. At most one of TargetHeight/ScaleHeight may be set.")

public:
    ImageResize();
    ~ImageResize() override;
};

} // namespace RetroManager
