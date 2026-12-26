#pragma once

#include <iosfwd>
#include <string_view>

#include "ImageTool/JsonLine.h"

namespace RetroManager
{

// The lines every command writes the same way.
class ImageToolLines
{
public:
    ImageToolLines() = delete;

    // {"path":...,"error":...}
    static void WriteFailure(std::ostream& out, std::string_view path, std::string_view message);
    // {"summary":{...}} from the counts the command collected, as the last line of its output.
    static void WriteSummary(std::ostream& out, const JsonLine& counts);
};

} // namespace RetroManager
