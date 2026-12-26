#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// list <image> <folder> [--recursive] [--include p]... [--exclude p]...: one JSON line per entry
// {"path","type":"file|dir|link","size","modified","target","resolves"}, then the summary. A link is listed with the size and kind of
// what it leads to ("resolves": file, dir, or why not), never walked into. Exit code 0, or 1 when the folder or something in it
// could not be read.
class ListCommand
{
public:
    ListCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source);
};

} // namespace RetroManager
