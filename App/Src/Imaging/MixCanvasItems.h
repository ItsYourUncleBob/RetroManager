#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Imaging/MixComposeResult.h"
#include "Imaging/MixEdit.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

// One layer as a rotated rectangle on the canvas (what the editor's canvas view shows as an outline). `id` is the layer's UniqueId bits, so the mapping
// to the layer is stable across recompositions. The box is the unrotated one in canvas coordinates; the rotation is turned about the pivot, given as a
// fraction of the box.
struct MixCanvasItem
{
    std::uint64_t id = 0;
    std::string name;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double rotation = 0.0;
    double pivotX = 0.5;
    double pivotY = 0.5;
    bool selectable = true;
    bool movable = true;
    bool resizable = true;
    bool rotatable = true;
    // Anything of the layer was drawn (a hidden layer, or a group without content, has no picture).
    bool drawn = true;
};

// The outlines of a composed level, with what is needed to turn a drag back into values.
struct MixCanvasItemSet
{
    // Back to front (the last is on top); hidden layers first, so that they never hide a visible one.
    std::vector<MixCanvasItem> items;
    // The same order: what MixEdit needs for each item.
    std::vector<MixLayerGeometry> layers;
    // Layers that have no box (a Natural layer without content has an empty box): nothing is shown for them.
    std::vector<std::string> empty;
    // "Logo: an ancestor is rotated, so it cannot be dragged here".
    std::vector<std::string> fixed;

    [[nodiscard]] const MixLayerGeometry* GeometryOf(std::uint64_t id) const;
    [[nodiscard]] const MixCanvasItem* ItemOf(std::uint64_t id) const;
};

// Makes the outlines from the plan of the shown level and what the compositor placed. Pure: no model, no UI.
//
// A visible layer's outline is its placed box (the corners the compositor reported, with every rotation applied, turned back into an unrotated box
// and a rotation about the pivot). It may be moved, resized and rotated when it is a top-level layer, or a nested one whose parent and ancestors are
// unrotated (the inverse of the layout is exact only then); a nested layer below a rotated ancestor is only selectable. A hidden layer, and the layers
// inside it, get an outline too (placed from their own values and the size of their file, ignoring image operations and the rotation of ancestors) that
// can be selected but not dragged, so that they can be found.
class MixCanvasItems
{
public:
    MixCanvasItems() = delete;

    [[nodiscard]] static MixCanvasItemSet Build(const MixLevelPlan& level, const MixComposeResult& result);
};

} // namespace RetroManager
