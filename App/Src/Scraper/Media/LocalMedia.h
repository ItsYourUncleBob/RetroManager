#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Media/MediaSelection.h"
#include "Systems/RetroSystemTable.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;
class RetroSystem;
class ScraperGameMedia;

// A local image file as it was checked.
struct LocalImageInfo
{
    // Absolute, normalised; this is the storage location (the file is used where it is, never copied into the cache).
    std::filesystem::path file;
    std::uint64_t size = 0;
    // 0 when the format has no pixel size (an SVG).
    int width = 0;
    int height = 0;
};

// Using a picture from the person's own folders: referenced IN PLACE (the storage location is the absolute path, the source is Local, there is no
// URL, CRC or region; the size, width and height are read from the file), a cache record of source Local is added under the cache lock and
// saved, and the record is applied to the node like a selection (one undo step, Locked set, optionally pinned as preferred).
//
// Rejected before anything is touched: a file that does not exist, a file that is not an image (PNG, JPEG, GIF, BMP, TGA, WebP are recognised
// by their first bytes; an SVG by its extension and an "<svg" tag), and a file inside the scrape cache's own LaunchBox or ScreenScraperCache
// folder (those are the cache's data, not pictures to refer to).
//
// "Add local media" is for a media type the game (or system) has no node for yet (MissingGameTypes): the new node is attached to a slot only when
// exactly ONE configured slot (never a mix source) has the type in its chain and that slot has no node of its own yet; otherwise the node is left
// orphaned (no owner). The code never guesses between slots and never attaches to a mix source, which would silently change what the mix draws.
//
// Threading: MAIN THREAD (it reads the file, takes the cache lock briefly, and changes the document through its command stack).
class LocalMedia
{
public:
    LocalMedia() = delete;

    // Checks the file (see above). `cacheRoot` may be empty (then the folder rule is not applied).
    [[nodiscard]] static std::expected<LocalImageInfo, GenericData::Error> Inspect(const std::filesystem::path& file, const std::filesystem::path& cacheRoot);

    // Use the file for a slot of the game (the node is made when the slot has none, typed with the slot's own primary media type) / for a node no slot
    // owns / for a slot of the system.
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> UseForGameSlot(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                            const RetroSystemTable& table, const RetroGame& game,
                                                                                            const GenericData::UniqueId& slotId,
                                                                                            const std::filesystem::path& file, bool makePreferred);
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> UseForGameNode(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                            const RetroSystemTable& table, const RetroGame& game,
                                                                                            ScraperGameMedia& node, const std::filesystem::path& file,
                                                                                            bool makePreferred);
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> UseForSystemSlot(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                              const RetroSystemTable& table, const RetroSystem& system,
                                                                                              const GenericData::UniqueId& slotId,
                                                                                              const std::filesystem::path& file, bool makePreferred);

    // The media types the game (or the system) has no scraped node of, whoever owns the nodes: what "Add Local Media" offers.
    [[nodiscard]] static std::vector<GameImageMediaType> MissingGameTypes(const RetroGame& game);
    [[nodiscard]] static std::vector<SystemImageMediaType> MissingSystemTypes(const RetroSystem& system);
    // The slot a new node of `type` would belong to: the id of the one configured slot whose chain has the type and that has no node yet; null when
    // there is none, several, or only a mix source.
    [[nodiscard]] static GenericData::UniqueId OwningSlotFor(const GenericData::GDDocument& document, const RetroGame& game, GameImageMediaType type);

    // A new node of `type` holding the file (a new undo step), owned by OwningSlotFor(...) or orphaned.
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> AddGameMedia(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                          const RetroSystemTable& table, const RetroGame& game,
                                                                                          GameImageMediaType type, const std::filesystem::path& file,
                                                                                          bool makePreferred);
    [[nodiscard]] static std::expected<SelectionResult, GenericData::Error> AddSystemMedia(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                                            const RetroSystemTable& table, const RetroSystem& system,
                                                                                            SystemImageMediaType type, const std::filesystem::path& file,
                                                                                            bool makePreferred);
};

} // namespace RetroManager
