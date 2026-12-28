#pragma once

#include <memory>
#include <string>
#include <vector>

#include "GDImage.h"
#include "GDImageGeometry.h"
#include "UniqueId.h"

namespace RetroManager
{

// Where one layer ended up on the canvas, for an editor that draws outlines over the picture and turns a drag back into Pos, FitSize,
// Scale and Rotation.
struct MixPlacedLayer
{
    GenericData::UniqueId layerId;
    std::string name;
    // 0 for a top-level layer; `parent` is the index of the parent layer in the list (-1 for a top-level layer). A parent comes before its
    // children.
    int depth = 0;
    int parent = -1;
    // The unrotated box of the layer in the coordinates of its parent box (the canvas for a top-level layer: then these are canvas
    // coordinates), with the layer's own Rotation about the pivot, which is at (left + pivotX, top + pivotY) in the same coordinates.
    double left = 0.0;
    double top = 0.0;
    double width = 0.0;
    double height = 0.0;
    double rotation = 0.0;
    double pivotX = 0.0;
    double pivotY = 0.0;
    // The four corners of the box on the canvas (top-left, top-right, bottom-right, bottom-left of the unrotated box), with every rotation of the
    // layer and its ancestors applied. For a top-level layer this is the rotated rectangle of the outline.
    GenericData::GDPoint2D corners[4];
    // The sum of the layer's own rotation and those of its ancestors (degrees).
    double totalRotation = 0.0;
    // The layer's own opacity, and whether anything of it was drawn (a group layer without content or a layer without a picture is not).
    double opacity = 1.0;
    bool drawn = false;
};

// The result of composing a level of a plan.
struct MixComposeResult
{
    std::shared_ptr<const GenericData::GDImage> image;
    // The index of the level that was composed.
    int level = -1;
    // Every visible layer of the level, parents before children, siblings in the order they were drawn (back to front).
    std::vector<MixPlacedLayer> layers;
    // Warnings of the image operations ("Resize: ... conflict ...").
    std::vector<std::string> warnings;
};

} // namespace RetroManager
