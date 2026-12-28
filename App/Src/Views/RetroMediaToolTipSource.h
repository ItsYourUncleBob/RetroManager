#pragma once

#include <string>

#include "Foundation/GDEGeometry.h"
#include "Models/GDEGridModel.h"
#include "Widgets/GDEGridView.h"

namespace RetroManager
{

// What a media grid model offers a grid view for the tooltip of the cell under the pointer (the Media panel and Bulk Classify). A model implements it
// next to GDEGridModel; the grid views of this application ask it through TextAt.
class RetroMediaToolTipSource
{
public:
    virtual ~RetroMediaToolTipSource() = default;

    // The tooltip of an item; empty for none.
    [[nodiscard]] virtual std::string ToolTipOfItem(int item) const = 0;

    // The tooltip of the cell of `grid` under the local point, and the cell's rectangle as the region; empty (region untouched) when the model has none.
    [[nodiscard]] static std::string TextAt(const GenericData::GDEGridView& grid, GenericData::GDEPoint local, GenericData::GDERect& region)
    {
        const auto* source = dynamic_cast<const RetroMediaToolTipSource*>(grid.Model());
        const int item = source != nullptr ? grid.ItemAt(local) : -1;
        if (item < 0)
            return {};
        std::string text = source->ToolTipOfItem(item);
        if (!text.empty())
            region = grid.ItemRect(item);
        return text;
    }
};

} // namespace RetroManager
