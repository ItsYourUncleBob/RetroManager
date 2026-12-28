#pragma once

#include <string>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Imaging/MixLayout.h"
#include "UniqueId.h"

namespace RetroManager
{

class MixLayer;

// What the editor knows about one layer of the shown level, to turn a drag of its outline back into property values. Plain data made from the plan and
// the placed geometry (MixCanvasItems).
struct MixLayerGeometry
{
    GenericData::UniqueId layerId;
    std::string name;
    // The layer's current values (what is in the model).
    MixLayoutValues values;
    // A solid-colour layer (it has no natural size).
    bool solidColour = false;
    // The placed box (size after the layout rules) and the box of the parent, in canvas units (the canvas for a top-level layer).
    double boxWidth = 0.0;
    double boxHeight = 0.0;
    double parentWidth = 0.0;
    double parentHeight = 0.0;
    // Where the parent's unrotated box starts on the canvas (0, 0 for a top-level layer). Exact only while the parent and its ancestors are unrotated.
    double parentCanvasX = 0.0;
    double parentCanvasY = 0.0;
    bool topLevel = true;
    // Moving, resizing and rotating write exact values: a top-level layer, or a nested layer whose parent and ancestors are unrotated.
    bool editable = true;
    // The layer is not drawn (hidden, or inside a hidden layer): only selectable.
    bool hidden = false;
    // Why the layer cannot be dragged ("an ancestor is rotated"), empty when it can.
    std::string reason;
};

// A box on the canvas as the canvas view reports it: the unrotated top-left, the size, the rotation in degrees about the pivot.
struct MixDragBox
{
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double rotation = 0.0;
};

// What a drag writes to the layer.
struct MixEditResult
{
    enum class Kind
    {
        None,
        Move,
        Resize,
        Rotate
    };

    Kind kind = Kind::None;
    // Transform.Pos
    bool setsPos = false;
    double posX = 0.0;
    double posY = 0.0;
    // Transform.Scale (SizeMode Natural of a layer with content) or Transform.FitSize (every other case)
    bool setsScale = false;
    double scaleX = 1.0;
    double scaleY = 1.0;
    bool setsFitSize = false;
    double fitWidth = 0.0;
    double fitHeight = 0.0;
    // Transform.Rotation
    bool setsRotation = false;
    double rotation = 0.0;

    [[nodiscard]] bool Changes() const { return setsPos || setsScale || setsFitSize || setsRotation; }
    // "Move Layer", "Resize Layer", "Rotate Layer"; empty for None.
    [[nodiscard]] std::string UndoText() const;
};

// Turns what the person did on the canvas into the values of the layer (no model, no UI) and writes them in one undo step.
//
// Values are rounded so that the project file stays readable: positions and sizes to 0.01, the rotation to 0.1 degree, a scale to 0.001. A value that
// is the same after rounding is not written. FitWithin keeps the aspect ratio of the picture, so the box after a resize may differ from the box that was
// dragged on one axis (the position is computed for the box that results, with the dragged top-left kept); the recomposite shows it.
class MixEdit
{
public:
    MixEdit() = delete;

    // The edit for a drag that started at `before` and ended at `after`: a changed rotation is a Rotate, else a changed size a Resize (the size, and the
    // position when the top-left moved), else a changed position a Move. Nothing changed (or a layer that is not editable): Kind None.
    [[nodiscard]] static MixEditResult FromDrag(const MixLayerGeometry& layer, const MixDragBox& before, const MixDragBox& after);
    // An arrow key moved the box by (dx, dy) canvas units.
    [[nodiscard]] static MixEditResult FromNudge(const MixLayerGeometry& layer, const MixDragBox& before, double dx, double dy);

    // Writes the values that differ from the layer's now through a GDTransaction named after the edit: one undo step; false (nothing written) when
    // nothing differs or a value cannot be set (`problem` says why).
    static bool Apply(GenericData::GDCommandStack& stack, MixLayer& layer, const MixEditResult& edit, std::string& problem);

    static double RoundPosition(double value);
    static double RoundRotation(double value);
    static double RoundScale(double value);
};

} // namespace RetroManager
