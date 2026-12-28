#include "Imaging/MixEdit.h"

#include <cmath>

#include "Data/Mix/MixLayer.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Vector.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr double Epsilon = 1e-6;

double RoundTo(double value, double step)
{
    return std::round(value / step) * step;
}

bool Differs(double a, double b)
{
    return std::abs(a - b) > Epsilon;
}

// Two angles in degrees that are the same direction (270 and -90) do not differ.
bool AngleDiffers(double a, double b)
{
    const double turn = std::fmod(a - b, 360.0);
    return std::abs(turn) > Epsilon && std::abs(std::abs(turn) - 360.0) > Epsilon;
}

bool SetProperty(GDTransaction& transaction, MixLayer& layer, const char* name, Value value, std::string& problem)
{
    auto command = GDSetPropertyCommand::Create(layer, name, std::move(value));
    if (!command)
    {
        problem = std::string(name) + " could not be set: " + command.error().ToString();
        return false;
    }
    transaction.Execute(std::move(*command));
    return true;
}

} // namespace

std::string MixEditResult::UndoText() const
{
    switch (kind)
    {
    case Kind::Move:
        return "Move Layer";
    case Kind::Resize:
        return "Resize Layer";
    case Kind::Rotate:
        return "Rotate Layer";
    case Kind::None:
        break;
    }
    return {};
}

double MixEdit::RoundPosition(double value)
{
    return RoundTo(value, 0.01) + 0.0;
}

double MixEdit::RoundRotation(double value)
{
    return RoundTo(value, 0.1) + 0.0;
}

double MixEdit::RoundScale(double value)
{
    return RoundTo(value, 0.001) + 0.0;
}

MixEditResult MixEdit::FromDrag(const MixLayerGeometry& layer, const MixDragBox& before, const MixDragBox& after)
{
    MixEditResult edit;
    if (!layer.editable || layer.hidden)
        return edit;
    const MixLayoutValues& v = layer.values;

    if (AngleDiffers(before.rotation, after.rotation))
    {
        const double rotation = RoundRotation(after.rotation);
        if (AngleDiffers(rotation, RoundRotation(v.rotation)))
        {
            edit.kind = MixEditResult::Kind::Rotate;
            edit.setsRotation = true;
            edit.rotation = rotation;
        }
        return edit;
    }

    const bool resized = Differs(before.width, after.width) || Differs(before.height, after.height);
    const double left = after.x - layer.parentCanvasX;
    const double top = after.y - layer.parentCanvasY;

    if (resized && after.width > Epsilon && after.height > Epsilon)
    {
        // The natural size of the content: the box divided by Scale for a Natural layer (the box is what Natural makes of it), the box itself for the
        // other modes (FitWithin only needs its aspect ratio).
        double contentWidth = layer.boxWidth;
        double contentHeight = layer.boxHeight;
        if (v.sizeMode == SizeFitMode::Natural && !layer.solidColour && std::abs(v.scaleX) > Epsilon && std::abs(v.scaleY) > Epsilon)
        {
            contentWidth = layer.boxWidth / v.scaleX;
            contentHeight = layer.boxHeight / v.scaleY;
        }
        const MixSizeEdit size = MixLayout::SizeForBox(v, contentWidth, contentHeight, layer.solidColour, after.width, after.height);
        MixLayoutValues next = v;
        if (size.setsScale)
        {
            next.scaleX = RoundScale(size.scaleX);
            next.scaleY = RoundScale(size.scaleY);
            if (Differs(next.scaleX, RoundScale(v.scaleX)) || Differs(next.scaleY, RoundScale(v.scaleY)))
            {
                edit.setsScale = true;
                edit.scaleX = next.scaleX;
                edit.scaleY = next.scaleY;
            }
        }
        else
        {
            next.fitWidth = RoundPosition(size.fitWidth);
            next.fitHeight = RoundPosition(size.fitHeight);
            if (Differs(next.fitWidth, RoundPosition(v.fitWidth)) || Differs(next.fitHeight, RoundPosition(v.fitHeight)))
            {
                edit.setsFitSize = true;
                edit.fitWidth = next.fitWidth;
                edit.fitHeight = next.fitHeight;
            }
        }
        // The box that results (FitWithin keeps the aspect), placed with the dragged top-left.
        const MixPlacement placed = MixLayout::Place(next, contentWidth, contentHeight, layer.solidColour, layer.parentWidth, layer.parentHeight);
        double posX = 0.0;
        double posY = 0.0;
        MixLayout::PosForTopLeft(next, placed.width, placed.height, layer.parentWidth, layer.parentHeight, left, top, posX, posY);
        posX = RoundPosition(posX);
        posY = RoundPosition(posY);
        if (Differs(posX, RoundPosition(v.posX)) || Differs(posY, RoundPosition(v.posY)))
        {
            edit.setsPos = true;
            edit.posX = posX;
            edit.posY = posY;
        }
        if (edit.Changes())
            edit.kind = MixEditResult::Kind::Resize;
        return edit;
    }

    if (Differs(before.x, after.x) || Differs(before.y, after.y))
    {
        double posX = 0.0;
        double posY = 0.0;
        MixLayout::PosForTopLeft(v, layer.boxWidth, layer.boxHeight, layer.parentWidth, layer.parentHeight, left, top, posX, posY);
        posX = RoundPosition(posX);
        posY = RoundPosition(posY);
        if (Differs(posX, RoundPosition(v.posX)) || Differs(posY, RoundPosition(v.posY)))
        {
            edit.kind = MixEditResult::Kind::Move;
            edit.setsPos = true;
            edit.posX = posX;
            edit.posY = posY;
        }
    }
    return edit;
}

MixEditResult MixEdit::FromNudge(const MixLayerGeometry& layer, const MixDragBox& before, double dx, double dy)
{
    MixDragBox after = before;
    after.x += dx;
    after.y += dy;
    return FromDrag(layer, before, after);
}

bool MixEdit::Apply(GDCommandStack& stack, MixLayer& layer, const MixEditResult& edit, std::string& problem)
{
    if (!edit.Changes())
        return false;
    GDTransaction transaction(stack, edit.UndoText());
    if (edit.setsPos &&
        !SetProperty(transaction, layer, "Transform.Pos", Value::From(Vector2{static_cast<float>(edit.posX), static_cast<float>(edit.posY)}), problem))
        return false;
    if (edit.setsScale &&
        !SetProperty(transaction, layer, "Transform.Scale", Value::From(Vector2{static_cast<float>(edit.scaleX), static_cast<float>(edit.scaleY)}), problem))
        return false;
    if (edit.setsFitSize && !SetProperty(transaction, layer, "Transform.FitSize",
                                         Value::From(Vector2{static_cast<float>(edit.fitWidth), static_cast<float>(edit.fitHeight)}), problem))
        return false;
    if (edit.setsRotation && !SetProperty(transaction, layer, "Transform.Rotation", Value::From(static_cast<float>(edit.rotation)), problem))
        return false;
    transaction.Commit();
    return true;
}

} // namespace RetroManager
