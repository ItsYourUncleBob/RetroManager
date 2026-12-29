#pragma once

#include <vector>

#include "Data/RetroEnums.h"
#include "Scraper/Metadata/MetadataSourceKind.h"

namespace RetroManager
{

// Which sources text is read from, and in which order, for a choice of ImageSource (the setting MetadataSource has the values of the image source):
// Any and ScreenScraperFirst: ScreenScraper, then LaunchBox for what it left empty; LaunchBoxFirst: LaunchBox, then ScreenScraper; the Only values:
// that source alone. PixelcadeOnly says nothing about text and counts as Any. No instances.
class MetadataSourceOrder
{
public:
    MetadataSourceOrder() = delete;

    [[nodiscard]] static std::vector<MetadataSourceKind> For(ImageSource choice);
    // The choice that applies: a system configuration's when it says one (not Any), else the project's.
    [[nodiscard]] static ImageSource Effective(ImageSource systemChoice, ImageSource projectChoice);
};

} // namespace RetroManager
