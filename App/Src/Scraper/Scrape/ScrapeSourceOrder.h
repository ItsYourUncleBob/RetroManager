#pragma once

#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// Which sources a media candidate asks, and in which order (ported from the old SourceOrderFor and DimensionSearchSourcesFor). No instances.
class ScrapeSourceOrder
{
public:
    ScrapeSourceOrder() = delete;

    // ScreenScraperOnly: [ScreenScraper]; LaunchBoxOnly: [LaunchBox]; ScreenScraperFirst: [ScreenScraper, LaunchBox]; LaunchBoxFirst and Any:
    // [LaunchBox, ScreenScraper] (the snapshot resolves Any before a run, this is only the defensive default). PixelcadeOnly is not built in
    // this stage: no source.
    [[nodiscard]] static std::vector<MediaSource> For(ImageSource source);
    // The sources a dimension search gathers candidates from: the same single source for the "Only" values, both (LaunchBox, ScreenScraper)
    // for every other value; the order of `For` is used only to break ties between equally good candidates. PixelcadeOnly: none.
    [[nodiscard]] static std::vector<MediaSource> ForDimensionSearch(ImageSource source);
    // True for PixelcadeOnly: "not supported yet".
    [[nodiscard]] static bool IsUnsupported(ImageSource source) { return source == ImageSource::PixelcadeOnly; }
};

} // namespace RetroManager
