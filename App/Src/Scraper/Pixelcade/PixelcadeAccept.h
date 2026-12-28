#pragma once

#include <expected>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDTransaction.h"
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
//
// AcceptAll takes many entries in ONE transaction (one undo step, "Accept N Pixelcade Marquees"): an entry that is refused is reported and the others
// still go through. (A refused entry can leave the ScraperSystem / ScraperGame nodes it made on the way, which are harmless and are made anyway by the next
// accept; the refusals are all checked before the slot's node is touched.)
struct PixelcadeAcceptAllResult
{
    // One result per entry, in the order given: the result, or why the entry was refused.
    std::vector<std::expected<PixelcadeAcceptResult, GenericData::Error>> results;
    // How many entries were accepted (not refused).
    std::size_t accepted = 0;
};

class PixelcadeAccept
{
public:
    PixelcadeAccept() = delete;

    // The work of Accept inside a transaction the caller owns (and commits when Count() > 0).
    [[nodiscard]] static std::expected<PixelcadeAcceptResult, GenericData::Error> AcceptInto(GenericData::GDDocument& document,
                                                                                            GenericData::GDTransaction& transaction,
                                                                                            const PixelcadeReviewEntry& entry);
    // All the entries as one undo step.
    [[nodiscard]] static PixelcadeAcceptAllResult AcceptAll(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                           const std::vector<PixelcadeReviewEntry>& entries);

    [[nodiscard]] static std::expected<PixelcadeAcceptResult, GenericData::Error> Accept(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                        const PixelcadeReviewEntry& entry);
};

} // namespace RetroManager
