#pragma once

#include <string>

#include "Data/RetroEnums.h"

namespace RetroManager
{

class GameMediaSourceConfig;

// Whether the image a slot's node holds still fits the slot's configuration (Docs/Design/Scraping.md, "When a slot needs a scrape"). The one
// rule the snapshot builder (which slots need a scrape) and the slot resolver (the mark on a cell) both use, so that they always agree. Reads the
// model on the main thread, changes nothing. No instances.
//
// A node fits when its media type is one of the slot's chain types (the slot's own and those of its game media fallbacks) and its source is
// allowed by at least one level of the chain that has that media type. Regions and the wished dimensions are NOT compared: regions are a
// priority order, not a requirement, and re-ranking by size is what Re-evaluate Best Matches does.
class SlotConfigMatch
{
public:
    SlotConfigMatch() = delete;

    struct Result
    {
        bool fits = true;
        // When it does not fit: "media type no longer in the chain" or "source ScreenScraper no longer allowed".
        std::string reason;
    };

    // `Any` is the project's default source, and that (when it is `Any` too) is LaunchBoxFirst, as the scrape does.
    [[nodiscard]] static ImageSource Effective(ImageSource source, ImageSource projectDefault);
    // True when a candidate with this (effective or not) source setting may supply an image whose node source is `source`: the "...Only" values allow
    // one source, `Any` and the "...First" values allow ScreenScraper and LaunchBox, PixelcadeOnly allows Pixelcade (a Pixelcade match is recorded as
    // Local). An Unknown source (an imported node) is never judged and is always allowed. Local is not decided here: see Check.
    [[nodiscard]] static bool Allows(ImageSource effective, MediaSource source);

    // Does a node of `nodeType` and `nodeSource` fit the chain of `slot` (the slot itself, then its children)? Source Local fits only where the chain has a
    // StaticFileFallback (the one that produced it).
    [[nodiscard]] static Result Check(const GameMediaSourceConfig& slot, ImageSource projectDefault, GameImageMediaType nodeType, MediaSource nodeSource);

    // "ScreenScraper", "LaunchBox", "Local", "Pixelcade", "Unknown".
    [[nodiscard]] static std::string SourceName(MediaSource source);
};

} // namespace RetroManager
