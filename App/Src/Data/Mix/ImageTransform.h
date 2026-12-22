#pragma once

#include "Data/Mix/ImageOperation.h"

namespace RetroManager
{

// A raster translate and rotate of the pixels themselves, mid-pipeline (distinct from the layer's Transform component, which
// places the finished image). Rotation is applied about the image's own center first, then the translation; the canvas grows
// (transparent) to fit at each step so nothing is clipped.
class ImageTransform : public ImageOperation
{
    GD_CLASS(ImageTransform, ImageOperation)
    GD_CLASS_DISPLAY_NAME("Image Transform")
    GD_CLASS_ICON("crop_square")
    GD_IS_LEAF

    GD_PROPERTY(Vector2, Translation, Vector2())
    GD_ATTR_GROUP(Translation, "Transform")
    GD_ATTR_TOOLTIP(Translation, "Pixel offset applied after rotation. The canvas grows to fit -- nothing is clipped.")
    GD_PROPERTY(float, Rotation, 0.0f)
    GD_ATTR_GROUP(Rotation, "Transform")
    GD_ATTR_TOOLTIP(Rotation, "Degrees, clockwise. Applied about the image's own center before Translation; the canvas grows to fit the rotated bounds.")

public:
    ImageTransform();
    ~ImageTransform() override;
};

} // namespace RetroManager
