#pragma once

namespace RetroManager
{

// Why a slot may have alternatives (AlternativeSlotCheck, AlternativeCounts).
struct AlternativeAvailability
{
    // At least one picture other than the one the slot shows can be offered (AlternativeCandidates): this is the rule of the icon, and it is the
    // union of the three sources below. It is also the value a scrape stores in the node's HasAlternatives. NOT the node's flag.
    bool any = false;
    // The slot's node says so (ScraperGameMedia::HasAlternatives, set by a scrape). For information only: it can be stale, so it is not a reason.
    bool nodeFlag = false;
    // The media cache holds a picture (of a type of the slot's chain) other than the shown one. No file is looked at, so a record whose file is gone
    // can make it optimistic: the alternatives list itself skips such records.
    bool cache = false;
    // ScreenScraper's answer for the game (the shard of the system) lists a media of a type of the chain that is not the shown picture and not
    // in the cache already, and the type's source setting asks ScreenScraper.
    bool screenScraper = false;
    // LaunchBox's image index has such an image (and the source setting asks LaunchBox).
    bool launchBox = false;
};

} // namespace RetroManager
