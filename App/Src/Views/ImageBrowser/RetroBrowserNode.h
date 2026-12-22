#pragma once

#include <string>
#include <vector>

#include "Models/GDETreeModel.h"
#include "Sources/FileEntry.h"

namespace RetroManager
{

// One row of the image browser's tree: a file or folder of the image, or the single "Loading..." / error row that stands in a folder
// until its entries have been listed.
struct RetroBrowserNode
{
    enum class State
    {
        // A folder whose entries were not asked for yet.
        NotLoaded,
        // The listing runs on a worker.
        Loading,
        Loaded,
        // The listing failed; `error` says why.
        Failed
    };

    GenericData::GDETreeNodeId id = 0;
    GenericData::GDETreeNodeId parent = 0;
    FileEntry entry;
    // The share path ("/roms/snes/Game.sfc").
    std::string path;
    bool isPlaceholder = false;
    // A folder that can be opened (not a link to a folder, which is shown but not entered).
    bool expandable = false;
    State state = State::NotLoaded;
    std::string error;
    // The "Loading..." row of a folder; 0 for anything else.
    GenericData::GDETreeNodeId placeholder = 0;
    std::vector<GenericData::GDETreeNodeId> children;
    // For a placeholder: the folder it stands in.
    GenericData::GDETreeNodeId owner = 0;
};

} // namespace RetroManager
