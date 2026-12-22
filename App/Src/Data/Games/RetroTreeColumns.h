#pragma once

#include <string_view>

namespace RetroManager
{

// The ids of the project tree's columns. The data classes answer for these ids (GDItem::TreeCell); the editor extensions declare the
// columns under the same ids (width, alignment, tool tip), so this file is the only place the two meet.
struct RetroTreeColumns
{
    // An icon column: an X for an item that is not (effectively) included, blank otherwise.
    static constexpr std::string_view Included = "included";
    // A text column: the number of included games, on a system and on the Games container.
    static constexpr std::string_view Games = "games";
};

} // namespace RetroManager
