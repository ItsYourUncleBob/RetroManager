#include "Imaging/MixLayout.h"

#include <algorithm>
#include <cmath>

namespace RetroManager
{

MixPlacement MixLayout::Place(const MixLayoutValues& v, double contentWidth, double contentHeight, bool solidColour, double parentWidth,
                              double parentHeight)
{
    double boxWidth = 0.0;
    double boxHeight = 0.0;
    switch (v.sizeMode)
    {
    case SizeFitMode::Natural:
        if (solidColour)
        {
            boxWidth = v.fitWidth > 0.0 ? v.fitWidth : parentWidth;
            boxHeight = v.fitHeight > 0.0 ? v.fitHeight : parentHeight;
        }
        else
        {
            boxWidth = contentWidth * v.scaleX;
            boxHeight = contentHeight * v.scaleY;
        }
        break;
    case SizeFitMode::FitWithin:
        if (!solidColour && contentWidth > 0.0 && contentHeight > 0.0 && v.fitWidth > 0.0 && v.fitHeight > 0.0)
        {
            const double factor = std::min(v.fitWidth / contentWidth, v.fitHeight / contentHeight);
            boxWidth = contentWidth * factor;
            boxHeight = contentHeight * factor;
        }
        else
        {
            boxWidth = v.fitWidth;
            boxHeight = v.fitHeight;
        }
        break;
    case SizeFitMode::Stretch:
        boxWidth = v.fitWidth;
        boxHeight = v.fitHeight;
        break;
    }

    MixPlacement placement;
    placement.width = boxWidth;
    placement.height = boxHeight;
    placement.left = v.anchorX * parentWidth + v.posX - v.originX * boxWidth;
    placement.top = v.anchorY * parentHeight + v.posY - v.originY * boxHeight;
    placement.pivotX = v.originX * boxWidth;
    placement.pivotY = v.originY * boxHeight;
    placement.rotation = v.rotation;
    placement.opacity = std::clamp(std::isnan(v.opacity) ? 1.0 : v.opacity, 0.0, 1.0);
    placement.zIndex = v.zIndex;
    placement.visible = v.visible;
    return placement;
}

void MixLayout::PosForTopLeft(const MixLayoutValues& v, double boxWidth, double boxHeight, double parentWidth, double parentHeight, double left,
                              double top, double& posX, double& posY)
{
    posX = left - v.anchorX * parentWidth + v.originX * boxWidth;
    posY = top - v.anchorY * parentHeight + v.originY * boxHeight;
}

MixSizeEdit MixLayout::SizeForBox(const MixLayoutValues& v, double contentWidth, double contentHeight, bool solidColour, double newWidth,
                                  double newHeight)
{
    MixSizeEdit edit;
    edit.fitWidth = v.fitWidth;
    edit.fitHeight = v.fitHeight;
    edit.scaleX = v.scaleX;
    edit.scaleY = v.scaleY;
    if (v.sizeMode == SizeFitMode::Natural && !solidColour && contentWidth > 0.0 && contentHeight > 0.0)
    {
        edit.setsScale = true;
        edit.scaleX = newWidth / contentWidth;
        edit.scaleY = newHeight / contentHeight;
        return edit;
    }
    edit.fitWidth = newWidth;
    edit.fitHeight = newHeight;
    return edit;
}

} // namespace RetroManager
