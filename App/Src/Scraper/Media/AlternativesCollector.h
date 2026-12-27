#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// One picture the cache can offer for a slot.
struct AlternativeEntry
{
    // A copy of the cache record (with its id).
    MediaRecord record;
    // The file it resolves to (it exists).
    std::filesystem::path file;
    // It is the image the slot's node shows now.
    bool isCurrent = false;
    // It is pinned for the slot (its own primary media type) in the cache.
    bool isPreferred = false;
    // Filed under another game's name (or another media type than the slot's chain has): the current image of a node can be one.
    bool filedElsewhere = false;
    // "Box Front - ScreenScraper (US)".
    std::string label;
};

// The pictures the cache already has for a slot, to choose from: every cache record of the game's cache name whose media type is in the slot's
// chain, in chain order (and the cache's order within a type), without the peeked-only records (no file) and the records whose file does not exist.
// When the current node's file is not among them, the record with that storage location (of any game or type) comes first, so the person always
// sees what is in use; and the same picture is listed once (the same non-empty source URL, or the same non-empty CRC; the current one wins).
// For a system slot the same by system media type.
//
// READ ONLY: it never prunes the store (a record whose file is gone is only skipped; Verify Media Cache removes them) and writes nothing.
// Threading: main thread, over a MediaCacheStore nobody changes meanwhile (a store that a run is using must not be read). The slow part is one
// file check per record offered; pass a cached MediaFileCheck to make a second call cheap.
class AlternativesCollector
{
public:
    AlternativesCollector() = delete;

    // `resolved`/`slot`: from ScrapedSlotResolver::ResolveGame(game, true) (the slot's chain types, its node, the cache name and root). The platform
    // is the system table's cache id of the game's system.
    [[nodiscard]] static std::vector<AlternativeEntry> ForGameSlot(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                   const ResolvedSlot& slot, MediaFileCheck* files = nullptr);
    [[nodiscard]] static std::vector<AlternativeEntry> ForSystemSlot(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                     const ResolvedSlot& slot, MediaFileCheck* files = nullptr);
    // For a node no slot owns (an orphan): the records of its own type, the current one first.
    [[nodiscard]] static std::vector<AlternativeEntry> ForGameNode(const MediaCacheStore& cache, const RetroSystemTable& table, const ResolvedSlots& resolved,
                                                                   const ResolvedOrphan& orphan, MediaFileCheck* files = nullptr);

    // The same picture: the same source URL, or the same CRC (an empty value never matches).
    [[nodiscard]] static bool SamePicture(const MediaRecord& a, const MediaRecord& b);
};

} // namespace RetroManager
