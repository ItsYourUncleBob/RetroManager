#pragma once

#include "Data/RetroEnums.h"

namespace RetroManager
{

// The placement values of one layer, as plain numbers (read from its MixTransform and MixDisplay components by the plan builder).
struct MixLayoutValues
{
    double posX = 0.0;
    double posY = 0.0;
    double anchorX = 0.0;
    double anchorY = 0.0;
    double originX = 0.0;
    double originY = 0.0;
    // Degrees, clockwise, about the point Origin x own box.
    double rotation = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    SizeFitMode sizeMode = SizeFitMode::Natural;
    double fitWidth = 0.0;
    double fitHeight = 0.0;
    double opacity = 1.0;
    double zIndex = 0.0;
    bool visible = true;

    bool operator==(const MixLayoutValues&) const = default;
};

// Where one layer is, in the coordinates of its parent box (the canvas for a top-level layer).
struct MixPlacement
{
    // The unrotated box of the layer.
    double left = 0.0;
    double top = 0.0;
    double width = 0.0;
    double height = 0.0;
    // Degrees, clockwise, about the point (left + pivotX, top + pivotY).
    double rotation = 0.0;
    double pivotX = 0.0;
    double pivotY = 0.0;
    // Clamped to 0..1.
    double opacity = 1.0;
    double zIndex = 0.0;
    bool visible = true;
};

// What a drag of a layer changes: a new Scale (SizeMode Natural of a layer with content) or a new FitSize (every other case).
struct MixSizeEdit
{
    bool setsScale = false;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double fitWidth = 0.0;
    double fitHeight = 0.0;
};

// The placement of a layer (the old ComputePlacedLayout) and its inverses for an editor. Pure functions of plain values: no model, no
// image, safe on any thread.
//
// Box size, by SizeMode. `content` is the natural size of the layer's picture after its image operations (0 x 0 when it has none).
//   Natural:   content x Scale.
//   FitWithin: the content fitted into FitSize keeping its aspect ratio; FitSize itself when the layer has no content or a size is 0.
//   Stretch:   FitSize.
// A solid-colour layer has no natural size: FitWithin and Stretch use FitSize, and Natural uses FitSize too on an axis where it is above
// 0, else the parent box on that axis (Scale is not used: a colour has nothing to multiply).
// Top-left = Anchor x parent box + Pos - Origin x own box. The rotation pivot is Origin x own box.
class MixLayout
{
public:
    MixLayout() = delete;

    [[nodiscard]] static MixPlacement Place(const MixLayoutValues& values, double contentWidth, double contentHeight, bool solidColour,
                                            double parentWidth, double parentHeight);

    // The Pos that puts the unrotated box of the layer at (left, top) of its parent box, keeping its other values. A rotation about the
    // pivot moves nothing at the pivot, so dragging a rotated layer moves its pivot by the same amount as its box.
    static void PosForTopLeft(const MixLayoutValues& values, double boxWidth, double boxHeight, double parentWidth, double parentHeight, double left,
                              double top, double& posX, double& posY);

    // What to write so that the layer's box becomes newWidth x newHeight (both above 0): Scale for Natural with content, else FitSize.
    // (FitWithin keeps the content's aspect inside the new FitSize, so a box dragged to another aspect ratio will be smaller than the drag
    // on one axis; the editor shows the box that results.)
    [[nodiscard]] static MixSizeEdit SizeForBox(const MixLayoutValues& values, double contentWidth, double contentHeight, bool solidColour,
                                                double newWidth, double newHeight);
};

} // namespace RetroManager
