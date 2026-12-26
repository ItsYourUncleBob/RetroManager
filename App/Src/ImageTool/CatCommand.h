#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// cat <image> <path>: the bytes of one file on standard output and nothing else there. A failure is one JSON line
// {"path","error"} on standard error. Exit code 0, or 1 when the file cannot be read (it may have been written in part).
class CatCommand
{
public:
    CatCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source);
};

} // namespace RetroManager
