#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Error.h"
#include "GDDocument.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/ResolvedSlot.h"
#include "Scraper/Scrape/ScrapeSlotCatalog.h"

namespace RetroManager
{

class GameMediaSourceConfig;
class RetroGame;
class RetroSystem;
class ScraperGame;
class ScraperSystemConfig;
class ScraperSystem;
class SystemMediaSourceConfig;

// What a game's (or a system's) slots show: for every slot that applies to its system, the node the slot owns, whether it has an image, the file,
// the label, the source and region, the lock and the priority; and the nodes no slot owns. The slots are those of ScrapeSlotCatalog (every
// ScraperGameMediaConfig of the configurations that cover the system, and every MixGameMediaSource a mix of those needs); a system's slots are its
// system media configurations.
//
// Threading: MAIN THREAD ONLY. It reads the document and the files on disk; nothing is written. A resolver keeps the list of configurations and the
// scraped games of each system it has seen (so that resolving thousands of games does not search the tree each time): after the scraper
// configuration or the set of ScraperSystem/ScraperGame nodes changes, call Refresh() (or make a new resolver). A ScraperGameMedia changing does
// not need it: the nodes are read at every call.
//
// Files: with a cached MediaFileCheck a file is looked at once (see there); without one every call asks the file system.
class ScrapedSlotResolver
{
public:
    // `files` may be null (an uncached check of the resolver's own). It must outlive the resolver.
    explicit ScrapedSlotResolver(const GenericData::GDDocument& document, MediaFileCheck* files = nullptr);

    // Forgets what was learned of the tree (the configurations, the scraped games): the next call reads them again.
    void Refresh();

    // The slots of a game. `full` false skips the labels, the source text, the type lists and the orphans (the missing-media index needs none of
    // them).
    [[nodiscard]] ResolvedSlots ResolveGame(const RetroGame& game, bool full = true);
    // The system media slots of a system and its nodes.
    [[nodiscard]] ResolvedSlots ResolveSystem(const RetroSystem& system, bool full = true);

    // The highest Priority of the game's configured slots (not mix sources) that have no existing file, or no value when none is missing.
    [[nodiscard]] std::optional<MediaPriority> MissingPriority(const RetroGame& game);

    // The slot of a game or system by its configuration id, in a resolution; null when it is not there.
    [[nodiscard]] static const ResolvedSlot* Find(const ResolvedSlots& resolved, const GenericData::UniqueId& slotId);

    // The scrape cache folder of the project, absolute (empty when the project has none).
    [[nodiscard]] const std::filesystem::path& CacheRoot() const { return m_cacheRoot; }
    // `ResolvedSlots::cacheName` is the ScraperGame's CacheName, else the game's own name (the name a first scrape chooses against the cache is not
    // known here).

    // The media types of a slot's chain (its own, then the fallbacks of the same kind), each once.
    [[nodiscard]] static std::vector<GameImageMediaType> GameTypesOf(const GameMediaSourceConfig& slot);
    [[nodiscard]] static std::vector<SystemImageMediaType> SystemTypesOf(const SystemMediaSourceConfig& slot);

private:
    struct SystemInfo
    {
        ScrapeSlotCatalog::SystemSlots slots;
        const ScraperSystem* scraped = nullptr;
        std::unordered_map<GenericData::UniqueId, const ScraperGame*> games;
    };

    void Load();
    SystemInfo& InfoOf(const RetroSystem& system);
    ResolvedSlot ResolveGameSlot(const ScrapeSlotCatalog::GameSlot& slot, const std::string& systemId, const ScraperGame* scrapedGame, const SystemInfo& info,
                                 bool full);
    ResolvedSlot ResolveSystemSlot(const ScrapeSlotCatalog::SystemSlot& slot, const std::string& systemId, const SystemInfo& info, bool full);
    static void Qualify(std::vector<ResolvedSlot>& slots);

    const GenericData::GDDocument& m_document;
    MediaFileCheck m_ownFiles;
    MediaFileCheck* m_files;
    bool m_loaded = false;
    std::filesystem::path m_cacheRoot;
    std::vector<const ScraperSystemConfig*> m_configs;
    std::unordered_map<GenericData::UniqueId, SystemInfo> m_systems;
};

} // namespace RetroManager
