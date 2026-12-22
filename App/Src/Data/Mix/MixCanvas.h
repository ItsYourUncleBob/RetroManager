#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What MixImage and MixImageFallback share: the canvas the layers are placed on. Never placed in the tree itself.
class MixCanvas : public GDItem
{
    GD_CLASS_ABSTRACT(MixCanvas, GDItem)

    GD_PROPERTY(Vector2, CanvasPixelSize, (Vector2{1024.0f, 1024.0f}))
    GD_ATTR_GROUP(CanvasPixelSize, "Canvas")
    GD_ATTR_TOOLTIP(CanvasPixelSize, "Reference canvas size in pixels -- the output image dimensions this mix bakes to, and the box top-level layers' Anchor resolves against.")

public:
    MixCanvas();
    ~MixCanvas() override;
};

} // namespace RetroManager
