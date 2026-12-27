#pragma once

#include <cstdint>
#include <string>

#include "Export/ExportAction.h"

namespace RetroManager
{

// What is done to one system's gamelist.xml: the merged text is computed by the planner, so what is shown is what is written.
struct ExportGameListWork
{
    std::string system;
    // "roms/snes/gamelist.xml".
    std::string path;
    // Add (no list yet), Replace (the merged text differs from what is there) or Keep (it is the same).
    ExportAction action = ExportAction::Keep;
    // The text to write (Add, Replace).
    std::string text;
    // Replace: the file that is there is first copied to this path ("roms/snes/gamelist.xml.bak").
    std::string backupPath;
    // Replace: the file that is there, as the plan saw it. The executor writes only when it is still so (a device or a person may have
    // changed it meanwhile); otherwise the list is not written and the failure says why.
    std::uint64_t existingSize = 0;
    std::int64_t existingTime = 0;
    std::size_t entriesAdded = 0;
    std::size_t entriesUpdated = 0;
    std::size_t entriesRemoved = 0;
};

} // namespace RetroManager
