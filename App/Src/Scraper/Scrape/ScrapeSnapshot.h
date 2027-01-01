#pragma once

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

// One thing a slot may be filled with: the slot itself (level 0) or one of its fallbacks. Plain data, read from the model before the run.
struct ScrapeCandidate
{
    enum class Kind
    {
        // A game image of `gameType` from a source.
        GameMedia,
        // The system's own image of `systemType` (a ScraperSystemMediaFallback under a game slot, or the system slot itself).
        SystemMedia,
        // A local file (StaticFileFallback).
        StaticFile
    };

    Kind kind = Kind::GameMedia;
    GameImageMediaType gameType = GameImageMediaType::BoxFront;
    SystemImageMediaType systemType = SystemImageMediaType::SystemLogo;
    // Never Any: Any is replaced by the project's DefaultSource, and that by LaunchBoxFirst, when the snapshot is made.
    ImageSource source = ImageSource::LaunchBoxFirst;
    // The order of this candidate: its RegionOverride alone, else the project's RegionPriority.
    std::vector<RegionEnum> regionPriority;
    // A non-zero component starts a dimension search (0 on one axis: that axis is ignored).
    int preferredWidth = 0;
    int preferredHeight = 0;
    double dimensionTolerance = 1.5;
    DimensionMatch dimensionMatch = DimensionMatch::Density;
    // StaticFile only: the file (relative paths are made absolute against the project folder).
    std::filesystem::path staticFile;

    bool HasDimensionSearch() const { return preferredWidth != 0 || preferredHeight != 0; }
};

// What the slot's node holds now (Re-evaluate Best Matches): the identity of the picture, to tell "the same pick" from a different one.
struct ScrapeCurrentMedia
{
    bool present = false;
    std::string sourceUrl;
    std::string crc;
    // The node's own media type (GameImageMediaType as an integer).
    std::int32_t mediaType = 0;
};

// One image to fill for one game (or, for a system slot, for one system): the ordered candidates, level 0 first.
struct ScrapeSlot
{
    // The id of the slot's configuration (a ScraperGameMediaConfig, a MixGameMediaSource, a ScraperSystemMediaConfig or a
    // MixSystemMediaSource): the ConfigRef of the ScraperGameMedia the result becomes.
    GenericData::UniqueId slotId;
    std::string slotName;
    bool isSystemSlot = false;
    std::vector<ScrapeCandidate> chain;
    // A ScraperGameMedia (or ScraperSystemMedia) of this slot whose file is gone: treated as missing, removed when the result is applied.
    GenericData::UniqueId staleNodeId;
    // Re-evaluate only: the node the slot has now, and whether a fallback filled it (then the primary is tried again).
    ScrapeCurrentMedia current;
    bool fallbackFilled = false;
    // A normal scrape only: the slot's unlocked node has a file but no longer fits the configuration (SlotConfigMatch); the text says why. The node is
    // `staleNodeId` and `current` describes it. It is replaced when a better image is found, and kept when none is.
    std::string mismatchReason;
};

// What the engine needs to know about one game. Games whose slots are all satisfied are not in a snapshot.
struct ScrapeGameWork
{
    GenericData::UniqueId gameId;
    std::string name;
    // The name the game's cache records are stored under: the ScraperGame's CacheName, else the current name (fixed when the result is applied).
    std::string cacheName;
    bool cacheNameIsNew = false;
    std::string romPath;
    std::string romFileName;
    // Where the ROM file is, for its size (RomSizeReader): the folder of the folder source the game's ROM came from (empty: none, so no size is sent)
    // and the system's folder in it.
    std::filesystem::path romSourceFolder;
    std::string romSystemFolder;
    std::string crc32;
    std::string md5;
    std::string sha1;
    // The ScraperGame's id when it has one, else the RetroGame's (as text), empty when unknown.
    std::string screenScraperGameId;
    std::vector<ScrapeSlot> slots;
};

// One system of a run.
struct ScrapeSystemWork
{
    // The system-table id (the roms folder name).
    std::string systemId;
    GenericData::UniqueId retroSystemId;
    // False for a system the table does not know: its games cannot be looked up in the cache or on ScreenScraper.
    bool known = false;
    // The old platform integer of the cache (CacheId).
    std::int32_t platform = 0;
    // ScreenScraper's system id, 0 when it has none.
    int screenScraperId = 0;
    std::vector<std::string> launchBoxNames;
    bool isArcade = false;
    // The system's id in Pixelcade marquee file names (the system table's PixelcadeId); empty: Pixelcade has no marquees for it.
    std::string pixelcadeId;
    std::vector<ScrapeGameWork> games;
    // The system's own images still to fill.
    std::vector<ScrapeSlot> systemSlots;
    // The system media types the system already has with a file on disk (a SystemMedia candidate that finds its type here needs nothing).
    std::set<SystemImageMediaType> existingSystemMedia;
};

// What a run was asked to cover.
enum class ScrapeScope
{
    // Every effectively included game of the project.
    Project,
    // Every effectively included game of one system.
    System,
    // Exactly these games, included or not.
    Games,
    // The system images of every system of the project, or of one.
    SystemImages
};

struct ScrapeScopeRequest
{
    ScrapeScope scope = ScrapeScope::Project;
    // System, SystemImages: the system id; SystemImages with an empty id covers every system.
    std::string systemId;
    // Games: the ids of the RetroGames.
    std::vector<GenericData::UniqueId> gameIds;
    // Alternatives only (Purpose::Alternatives): the id of the slot's configuration.
    GenericData::UniqueId slotId;
};

// Everything a run reads from the model, taken on the main thread before it starts (plan 7.2).
struct ScrapeSnapshot
{
    ScrapeScopeRequest request;
    std::filesystem::path projectFolder;
    // RetroProject::ScrapeCacheRoot, relative paths made absolute against the project folder; empty when the project has none.
    std::filesystem::path cacheRoot;
    std::vector<RegionEnum> globalRegionPriority;
    // ScraperConfig.PixelcadeMarqueesPath, absolute (relative paths are under the project folder); empty when it is not set. A run reads the folder once,
    // and only when a slot of the snapshot asks Pixelcade.
    std::filesystem::path pixelcadeFolder;
    // ScraperConfig.MaxVideoOrManualMegabytes in bytes: the largest single video or manual file a run downloads; 0: no limit.
    std::uint64_t maxFileBytes = 0;
    std::vector<ScrapeSystemWork> systems;

    // What the builder found.
    std::size_t gamesInScope = 0;
    std::size_t slotsInScope = 0;
    // Slots left out because the game already has the image (a node whose file exists).
    std::size_t slotsSatisfied = 0;
    // Slots left out because the node is Locked.
    std::size_t slotsLocked = 0;
    // Slots whose node points at a file that is gone.
    std::size_t slotsStale = 0;
    // Slots left out because the node refers to a file outside the cache that exists (the user's own choice: never replaced by the configuration rule).
    // Also counted in slotsSatisfied.
    std::size_t slotsOwnFile = 0;
    // Slots in the snapshot only because their node (with a file) no longer fits the configuration; the processor may still keep them (a pinned record).
    std::size_t slotsMismatched = 0;
    // Text notes for the report (a system the table does not know, ...).
    std::vector<std::string> notes;

    std::size_t SlotCount() const;
    std::size_t GameCount() const;
    bool IsEmpty() const { return SlotCount() == 0; }
};

} // namespace RetroManager
