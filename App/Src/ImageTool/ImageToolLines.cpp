#include "ImageTool/ImageToolLines.h"

namespace RetroManager
{

void ImageToolLines::WriteFailure(std::ostream& out, std::string_view path, std::string_view message)
{
    JsonLine line;
    line.Add("path", path).Add("error", message);
    line.Write(out);
}

void ImageToolLines::WriteSummary(std::ostream& out, const JsonLine& counts)
{
    JsonLine line;
    line.AddObject("summary", counts);
    line.Write(out);
}

} // namespace RetroManager
