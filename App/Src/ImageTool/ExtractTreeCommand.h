#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

// extract-tree <image> <folder> --to <target> [--include p]... [--exclude p]...: copies the files below a folder of the image (the
// patterns work as in list, on the path below the folder). The structure below the folder's parent is kept: extracting
// /roms/daphne/game.daphne to X gives X/game.daphne/... Files are extracted as by extract; a link to a file is extracted as that file,
// a link to a folder or one that leads nowhere is reported as skipped. Exit code as extract.
class ExtractTreeCommand
{
public:
    ExtractTreeCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image);
};

} // namespace RetroManager
