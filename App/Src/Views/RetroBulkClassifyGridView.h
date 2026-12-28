#pragma once

#include <string>
#include <vector>

#include "Foundation/GDEEvent.h"
#include "Signals.h"
#include "Views/RetroMediaToolTipSource.h"
#include "Widgets/GDEGridView.h"

namespace RetroManager
{

// The grid of the Bulk Classify dialog: a GDEGridView that turns Page Up and Page Down into page requests (the dialog's pages, not the grid's scrolling)
// and tells which cell files were dropped on (the OS file drop reaches the widget under the pointer).
class RetroBulkClassifyGridView : public GenericData::GDEGridView
{
public:
    // -1 for the previous page, +1 for the next one.
    GenericData::Signal<int> PageRequested;
    // The cell under the pointer and the files dropped on it. Files dropped on empty space are not handled.
    GenericData::Signal<int, const std::vector<std::string>&> FilesDroppedOn;

    std::string ToolTipAt(GenericData::GDEPoint local, GenericData::GDERect& region) const override
    {
        std::string text = RetroMediaToolTipSource::TextAt(*this, local, region);
        return text.empty() ? GDEGridView::ToolTipAt(local, region) : text;
    }

    bool OnKeyDown(const GenericData::GDEKeyEvent& event) override
    {
        if (event.key == GenericData::GDEKey::PageUp || event.key == GenericData::GDEKey::PageDown)
        {
            PageRequested.Emit(event.key == GenericData::GDEKey::PageUp ? -1 : 1);
            return true;
        }
        return GDEGridView::OnKeyDown(event);
    }

    bool OnFilesDropped(const GenericData::GDEFileDropEvent& event) override
    {
        const int item = ItemAt(MapFromWindow(event.windowPosition));
        if (item < 0 || event.paths.empty())
            return false;
        FilesDroppedOn.Emit(item, event.paths);
        return true;
    }
};

} // namespace RetroManager
