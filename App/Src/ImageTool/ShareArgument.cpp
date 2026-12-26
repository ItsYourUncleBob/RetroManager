#include "ImageTool/ShareArgument.h"

#include <algorithm>

#include "Sources/SharePath.h"

namespace RetroManager
{

std::string ShareArgument::Normalize(std::string_view argument)
{
    std::string text(argument);
    std::ranges::replace(text, '\\', '/');
    return SharePath::Clean(text);
}

} // namespace RetroManager
