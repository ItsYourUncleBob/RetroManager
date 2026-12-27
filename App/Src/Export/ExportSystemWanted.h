#pragma once

#include <string>
#include <vector>

#include "Export/ExportGameWanted.h"
#include "Export/ExportWantedFile.h"

namespace RetroManager
{

// What the sources gave one system.
struct ExportSystemWanted
{
    std::string folderName;
    // One per game of the system's snapshot, in its order.
    std::vector<ExportGameWanted> games;
    // The files of all its games (ROM sets, media) and its text files; a file two games share is listed twice.
    std::vector<ExportWantedFile> files;
};

} // namespace RetroManager
