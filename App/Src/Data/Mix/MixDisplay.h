#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// How a layer is shown: visibility, opacity and drawing order (kept apart from the placement in MixTransform).
class MixDisplay : public GDComponent
{
    GD_CLASS(MixDisplay, GDComponent)
    GD_CLASS_DISPLAY_NAME("Display")

    GD_PROPERTY(bool, Visible, true)
    GD_ATTR_GROUP(Visible, "Display")
    GD_ATTR_TOOLTIP(Visible, "Whether the layer is drawn")
    GD_PROPERTY(float, Opacity, 1.0f)
    GD_ATTR_WIDGET(Opacity, "Slider,Min=0,Max=1,Step=0.05,Decimals=2")
    GD_ATTR_GROUP(Opacity, "Display")
    GD_ATTR_TOOLTIP(Opacity, "0 is transparent, 1 is opaque")
    GD_PROPERTY(float, ZIndex, 0.0f)
    GD_ATTR_GROUP(ZIndex, "Display")
    GD_ATTR_TOOLTIP(ZIndex, "Drawing order among sibling layers: a higher value is drawn on top; equal values keep the tree order")

public:
    MixDisplay();
    ~MixDisplay() override;
};

} // namespace RetroManager
