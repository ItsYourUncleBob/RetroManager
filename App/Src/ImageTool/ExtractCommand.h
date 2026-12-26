#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/DiskImage.h"

namespace RetroManager
{

// extract <image> --to <folder> [--flat | --strip n] (<path>... | --from-list <file> | -): copies the named files out of the image
// (FileExtractor) below the folder, keeping their folders (/roms/snes/Game.sfc gives <folder>/roms/snes/Game.sfc), or all directly in
// the folder (--flat), or without the first n folders (--strip n). One line per file {"path","destination","size","crc32","md5",
// "sha1","status":"copied|present|conflict|error","seconds"}, then the summary. Exit code 0, or 1 when anything is a conflict or an
// error, or Ctrl+C stopped the run.
class ExtractCommand
{
public:
    ExtractCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image);
};

} // namespace RetroManager
