#pragma once

#include <span>
#include <string>

#include "ImageTool/ImageToolContext.h"

namespace RetroManager
{

// RetroImageTool without its console: parses the arguments (UTF-8, without the program name), opens the image and runs the command
// on the streams of the context. Returns the exit code of the program (0 done, 1 some items failed, 2 usage, 3 image unreadable).
class ImageToolRunner
{
public:
    ImageToolRunner() = delete;

    [[nodiscard]] static int Run(std::span<const std::string> arguments, ImageToolContext& context);
};

} // namespace RetroManager
