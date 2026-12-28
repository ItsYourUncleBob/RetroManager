#pragma once

#include <vector>

#include "Scraper/Media/MediaCell.h"
#include "Scraper/Media/ResolvedSlot.h"

namespace RetroManager
{

// Makes the cells of the Media panel from what a game (or a system) shows: one per slot in the order of the resolution (configured slots, then
// mix sources), then one per orphaned node. No window, no file access (the files were looked at by the resolver).
class MediaCellBuilder
{
public:
    MediaCellBuilder() = delete;

    // The text of a priority: "Priority: High".
    [[nodiscard]] static std::string PriorityText(MediaPriority priority);
    [[nodiscard]] static std::vector<MediaCell> Build(const ResolvedSlots& resolved);
};

} // namespace RetroManager
