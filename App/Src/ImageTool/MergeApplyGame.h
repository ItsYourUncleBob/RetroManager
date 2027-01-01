#pragma once

#include <string>
#include <vector>

#include "ImageTool/MergeApplyFile.h"
#include "ImageTool/MergePlanRow.h"

namespace RetroManager
{

// One "add" row of a plan after the checks of merge-apply.
struct MergeApplyGame
{
    MergePlanRow row;
    // The files, the start file first.
    std::vector<MergeApplyFile> files;
    // A game that is a folder (no checksums in the game list).
    bool folder = false;
    // A file the game needs is missing in the image: what is there is copied, the game gets no entry.
    bool incomplete = false;
    // Why nothing of the row is copied.
    std::string error;

    bool HasConflict() const
    {
        for (const MergeApplyFile& file : files)
        {
            if (file.conflict)
                return true;
        }
        return false;
    }
};

} // namespace RetroManager
