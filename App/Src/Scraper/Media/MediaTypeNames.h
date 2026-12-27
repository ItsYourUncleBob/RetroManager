#pragma once

#include <string>
#include <string_view>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// The words the media views show for a media type, a source and a region. Pure functions. The real class and enum names are never replaced
// anywhere else (repo rule); these are the labels of cells and lists only.
class MediaTypeNames
{
public:
    MediaTypeNames() = delete;

    // The enum name split into words: a space before a capital or a digit that follows a lower-case letter, and before the last capital of a
    // run of capitals when a lower-case letter follows ("BoxFront" is "Box Front", "Box3D" is "Box 3D",
    // "System3DRender" is "System 3D Render", "LogoHD" is "Logo HD"). The old tool split only before a capital that follows a non-capital.
    [[nodiscard]] static std::string Words(std::string_view enumName);
    [[nodiscard]] static std::string Display(GameImageMediaType type);
    [[nodiscard]] static std::string Display(SystemImageMediaType type);
    // "ScreenScraper (US)", "LaunchBox", "Local", "Unknown": the source, then the region in brackets when there is one (a code of two or three
    // letters, as ScreenScraper writes it, in capitals; LaunchBox's text as it is).
    [[nodiscard]] static std::string SourceAndRegion(MediaSource source, std::string_view region);
};

} // namespace RetroManager
