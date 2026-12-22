#pragma once

#include "Data/RetroEnums.h"
#include "Data/RetroDataBase.h"

namespace RetroManager
{

// The placement of a layer (the old transform component). Pos is a pixel offset measured from the point Anchor resolves to in the
// parent's box (the canvas for a top-level layer): topLeft = Anchor * parentBox + Pos - Origin * ownBox. The size of the box is
// derived from the layer's own content through Scale, SizeMode and FitSize, never from the parent.
class MixTransform : public GDComponent
{
    GD_CLASS(MixTransform, GDComponent)
    GD_CLASS_DISPLAY_NAME("Transform")

    GD_PROPERTY(Vector2, Pos, Vector2())
    GD_ATTR_GROUP(Pos, "Placement")
    GD_ATTR_TOOLTIP(Pos, "Pixel offset from the point Anchor resolves to within this layer's parent box (the canvas, for a top-level layer; the parent layer's box, once nested). (0,0) with Anchor at its default (0,0) means flush with the parent's top-left corner.")
    GD_PROPERTY(Vector2, Anchor, Vector2())
    GD_ATTR_GROUP(Anchor, "Placement")
    GD_ATTR_TOOLTIP(Anchor, "Normalized 0..1 fraction of the PARENT box (or canvas, for a top-level layer) that Pos is measured from. (0,0) = parent's top-left, (1,1) = parent's bottom-right, (0.5,0.5) = parent's center.")
    GD_PROPERTY(Vector2, Origin, Vector2())
    GD_ATTR_GROUP(Origin, "Placement")
    GD_ATTR_TOOLTIP(Origin, "Normalized 0..1 anchor within this layer's OWN box -- the point that sits at the Anchor+Pos-resolved location, and the rotation pivot. (0,0) = its own top-left corner, (0.5,0.5) = its own center.")
    GD_PROPERTY(float, Rotation, 0.0f)
    GD_ATTR_GROUP(Rotation, "Placement")
    GD_ATTR_TOOLTIP(Rotation, "Degrees, clockwise, about the Origin point.")
    GD_PROPERTY(Vector2, Scale, (Vector2{1.0f, 1.0f}))
    GD_ATTR_GROUP(Scale, "Size")
    GD_ATTR_TOOLTIP(Scale, "Multiplier on this layer's natural content size. Only read when SizeMode is Natural.")
    GD_PROPERTY(SizeFitMode, SizeMode, SizeFitMode::Natural)
    GD_ATTR_GROUP(SizeMode, "Size")
    GD_ATTR_TOOLTIP(SizeMode, "How this layer's box size is derived from its natural content size. Natural: content size * Scale. FitWithin: content aspect-fitted inside FitSize. Stretch: exactly FitSize, distorting if needed.")
    GD_PROPERTY(Vector2, FitSize, Vector2())
    GD_ATTR_GROUP(FitSize, "Size")
    GD_ATTR_TOOLTIP(FitSize, "Pixel constraint region used by SizeMode FitWithin and Stretch. Ignored by Natural.")

public:
    MixTransform();
    ~MixTransform() override;
};

} // namespace RetroManager
