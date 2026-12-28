#pragma once

#include <string>

#include "Views/RetroMediaToolTipSource.h"
#include "Widgets/GDEGridView.h"

namespace RetroManager
{

// The grid of the Media panel: a GDEGridView that shows the tooltip of the cell under the pointer (what a mix input is, why an image does not match
// the configuration).
class RetroMediaGridView : public GenericData::GDEGridView
{
public:
    std::string ToolTipAt(GenericData::GDEPoint local, GenericData::GDERect& region) const override
    {
        std::string text = RetroMediaToolTipSource::TextAt(*this, local, region);
        return text.empty() ? GDEGridView::ToolTipAt(local, region) : text;
    }
};

} // namespace RetroManager
