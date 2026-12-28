#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "GDDocument.h"
#include "GDItem.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Scraper/Media/MediaCell.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;

// Which games of a slot the Bulk Classify dialog lists.
enum class BulkClassifyFilter
{
    All,
    // The slot has no image.
    Missing,
    // The slot may have other pictures (MediaAvailability: the node's flag, the cache, the ScreenScraper shard, the LaunchBox index).
    HasAlternatives,
    // The slot's own node is not locked (a missing slot has none, so it is not locked either).
    NotLocked
};

// One slot the dialog can classify: a configured slot (never a mix source) that applies to a system of the games.
struct BulkClassifySlot
{
    GenericData::UniqueId slotId;
    // The slot's name, qualified with its configuration's name when two slots of the games share a name.
    std::string name;
};

// What the Bulk Classify dialog shows without a window: which games, which slots, which filter, and the cell of one game. No instances.
//
// The games: the effectively included games of the selected systems, or the selected games as they are (included or not), in the project's
// order (the order of the tree). The list of a slot and a filter holds the games whose system has the slot and that pass the filter.
//
// Threading: MAIN THREAD, reads the document and the file system (through the resolver's cached file check), changes nothing.
class BulkClassifyList
{
public:
    BulkClassifyList() = delete;

    // The games for a selection: for every selected system its effectively included games, plus the selected games; each once, in the project's order.
    [[nodiscard]] static std::vector<const RetroGame*> GamesFor(const GenericData::GDDocument& document, const std::vector<GenericData::GDObject*>& selection);

    // The configured slots that apply to the systems of the games, in configuration order, each once (a slot that several systems share is one entry).
    [[nodiscard]] static std::vector<BulkClassifySlot> SlotsFor(ScrapedSlotResolver& resolver, const std::vector<const RetroGame*>& games);

    // The ids of the games that have the slot and pass the filter, in the order of `games`. `availability` may be null (then HasAlternatives lists
    // the games whose node says so only).
    [[nodiscard]] static std::vector<GenericData::UniqueId> Filter(ScrapedSlotResolver& resolver, MediaAvailability* availability,
                                                                   const std::vector<const RetroGame*>& games, const GenericData::UniqueId& slotId,
                                                                   BulkClassifyFilter filter);

    // The cell of one game's slot, with the label of the dialog: the game's name, then " > Type" when a fallback filled the slot. `resolved` is a full
    // resolution of the game; false when the slot does not apply to it.
    [[nodiscard]] static bool CellFor(const ResolvedSlots& resolved, const RetroGame& game, const GenericData::UniqueId& slotId, MediaCell& cell);

    // The words of a filter ("All", "Missing", "Has Alternatives", "Not Locked").
    [[nodiscard]] static const char* FilterName(BulkClassifyFilter filter);
};

} // namespace RetroManager
