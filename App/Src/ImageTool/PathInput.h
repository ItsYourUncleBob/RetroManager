#pragma once

#include <expected>
#include <string>
#include <vector>

#include "Error.h"
#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"

namespace RetroManager
{

// The share paths a command was given: those on the command line, then those of --from-list <file>, then those read from standard
// input ('-'), each cleaned (ShareArgument), in this order, without repeats.
class PathInput
{
public:
    PathInput() = delete;

    [[nodiscard]] static std::expected<std::vector<std::string>, GenericData::Error> Collect(const ImageToolOptions& options, ImageToolContext& context);
};

} // namespace RetroManager
