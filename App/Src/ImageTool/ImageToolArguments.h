#pragma once

#include <expected>
#include <span>
#include <string>

#include "Error.h"
#include "ImageTool/ImageToolOptions.h"

namespace RetroManager
{

// Reads the command line (without the program name) into ImageToolOptions. An Error is a usage error (exit code 2) and says what is
// wrong. Options may stand anywhere after the command; "--" ends them; a lone "-" means "the paths come from standard input".
class ImageToolArguments
{
public:
    ImageToolArguments() = delete;

    [[nodiscard]] static std::expected<ImageToolOptions, GenericData::Error> Parse(std::span<const std::string> arguments);
};

} // namespace RetroManager
