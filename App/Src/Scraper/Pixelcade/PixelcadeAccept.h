#pragma once

#include <expected>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Pixelcade/PixelcadeReviewEntry.h"
#include "UniqueId.h"

namespace RetroManager
{

struct PixelcadeAcceptResult
{
    // The project changed (an undo step was made). False when the slot already held exactly this marquee and was locked.
    bool changed = false;
    // The slot had no node: one was made.
    bool nodeCreated = false;
    // The node that holds the marquee now.
    GenericData::UniqueId nodeId;
};

// "Accept" in Review Pixelcade Matches: the slot's node becomes the candidate file with source Pixelcade (the file is used where it is: its absolute
// path is the storage location, its size and pixel size are read from it) and is LOCKED (the person chose it, so a scrape or a re-evaluation never
// replaces it), as ONE undo step ("Accept Pixelcade Marquee"). The ScraperSystem and ScraperGame nodes are made when missing, and the game's CacheName is
// fixed as a selection does. It shares MediaNodeEdit and ScrapedNodes with MediaSelection and LocalMedia, but writes no record to the scrape cache: a
// Pixelcade file is in no cache (plan 5.7), so no cache lock is needed and nothing outside the project changes. Main thread.
//
// Refused with an Error, changing nothing: the game or the slot is not in the project any more, the file is gone or is not an image, or the slot's node
// is locked and holds another image (the person decided that already).
class PixelcadeAccept
{
public:
    PixelcadeAccept() = delete;

    [[nodiscard]] static std::expected<PixelcadeAcceptResult, GenericData::Error> Accept(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                        const PixelcadeReviewEntry& entry);
};

} // namespace RetroManager
