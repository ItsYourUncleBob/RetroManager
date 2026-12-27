#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Cache/MediaRecord.h"
#include "Systems/RetroSystemTable.h"
#include "UniqueId.h"

namespace RetroManager
{

class MediaCacheSession;
class RetroGame;
class RetroSystem;
class ScraperGameMedia;

// What a selection did.
struct SelectionResult
{
    // The project changed (an undo step was made). False when the slot already held exactly this image and was locked.
    bool changed = false;
    // The slot had no node: one was made (typed with the record's own media type, ConfigRef set).
    bool nodeCreated = false;
    // The record's file was filed under another game: it was copied into this game's folder as a new record of this game (the way a scrape does it).
    bool copiedIntoGameFolder = false;
    // The record was pinned for the slot in the cache.
    bool pinned = false;
    // The cache record the node mirrors now (the copy when the file was copied; with its id in the cache).
    MediaRecord record;
    // The node that holds the image now.
    GenericData::UniqueId nodeId;
    std::vector<std::string> notes;
};

// What ApplyToGame is given (the local-media classes use it too).
struct GameMediaTarget
{
    GenericData::GDDocument* document = nullptr;
    GenericData::GDCommandStack* stack = nullptr;
    const RetroSystemTable* table = nullptr;
    const RetroGame* game = nullptr;
    // The slot's configuration id: the slot's own node is written (made when missing). Null: `node`, or a new node with no owner.
    GenericData::UniqueId slotId;
    // A node no slot owns, to write into (used when slotId is null).
    ScraperGameMedia* node = nullptr;
    // The media type pinned when `makePreferred` (the primary type of the slot); -1: the record's own type.
    std::int32_t pinType = -1;
    bool makePreferred = false;
    // The undo step's text.
    std::string undoText = "Select";
    // Set Locked on the node (a direct assignment by the person: a scrape or a re-evaluation never replaces it).
    bool lock = true;
    // The caller's open cache session (it holds the lock, e.g. after adding a record); null: one is opened and saved here.
    MediaCacheSession* session = nullptr;
};

// Choosing an image for a slot: the one place that writes a person's choice into the project and the cache.
//
// A selection is ONE undo step through the document's command stack (a GDTransaction, like ScrapeResultApplier): the slot's own node is updated, or
// made when the slot has none (identity by the config reference, never by media type: two slots of one type each keep their own node), with the
// record's media type, storage location, source, URL, CRC, region and size, and `Locked` set so that no scrape or re-evaluation replaces the choice;
// the game's ScraperSystem and ScraperGame nodes are made when missing (with CacheName). Undo removes what the step made.
//
// The cache side is NOT part of undo (the old tool's convention; the cache is shared by projects): a record filed under another game is copied into
// this game's folder with a record of its own first; "make preferred" pins the record for the slot (SetPreferredForSlot, or the system variant) and
// saves MediaCache.dat atomically, under the cache lock. A pin stays when the selection is undone.
//
// Threading: MAIN THREAD, short: it takes the cache lock for the copy and the pin and fails with the "in use" error while a scrape run holds it.
class MediaSelection
{
public:
    MediaSelection() = delete;

    // `chosen` is a record the cache has (from AlternativesCollector). The slot is a ScraperGameMediaConfig or MixGameMediaSource applying to the game.
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> SelectForGameSlot(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                               const RetroSystemTable& table, const RetroGame& game,
                                                                                               const GenericData::UniqueId& slotId, const MediaRecord& chosen,
                                                                                               bool makePreferred);
    // A system slot: the system's node of the slot's chain is updated or made (a system node has no Locked and no config reference).
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> SelectForSystemSlot(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                                 const RetroSystemTable& table, const RetroSystem& system,
                                                                                                 const GenericData::UniqueId& slotId, const MediaRecord& chosen,
                                                                                                 bool makePreferred);
    // A node no slot owns (an orphan) takes the record; the pin is for the node's own media type.
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> SelectForGameNode(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                               const RetroSystemTable& table, const RetroGame& game,
                                                                                               ScraperGameMedia& node, const MediaRecord& chosen, bool makePreferred);

    // The general form (SelectForGameSlot and the local-media classes call it).
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> ApplyToGame(const GameMediaTarget& target, const MediaRecord& chosen);

    // "Make Preferred" alone: pins the record for the slot of media type `slotType` in the cache at `cacheRoot` (the record is found by its platform, game,
    // type and storage location, and added when it is a local file the cache does not list yet). Not undoable.
    [[nodiscard]] static std::expected<void, GenericData::Error> MakePreferred(const std::filesystem::path& cacheRoot, const MediaRecord& record,
                                                                              std::int32_t slotType);

    // Locks or unlocks the node: one undo step ("Lock" / "Unlock"); false when it already was so.
    [[nodiscard]] static std::expected<bool, GenericData::Error> SetLocked(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                          ScraperGameMedia& node, bool locked);
};

} // namespace RetroManager
