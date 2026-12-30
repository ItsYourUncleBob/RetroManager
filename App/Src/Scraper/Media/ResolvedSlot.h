#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "UniqueId.h"

namespace RetroManager
{

class MediaFallback;
class ScraperGameMedia;
class ScraperSystemMedia;

// What one slot of a game (or of a system) shows. Plain data over pointers into the model: valid until the model changes; main thread only.
struct ResolvedSlot
{
    // How the slot is filled.
    enum class Via
    {
        // Nothing: no node, and no fallback that has a file.
        None,
        // The slot's own node (ScraperGameMedia whose ConfigRef is the slot; for a system slot the ScraperSystemMedia of the slot's type). The node can
        // point at a file that is gone: then `resolved` is false.
        OwnNode,
        // No node of its own, but a ScraperSystemMediaFallback of the chain names a system image the system has.
        SystemImage,
        // No node of its own, but a StaticFileFallback of the chain names a file that exists.
        StaticFile
    };

    // The slot's configuration: a ScraperGameMediaConfig or MixGameMediaSource (game slot), a ScraperSystemMediaConfig or MixSystemMediaSource.
    const MediaFallback* config = nullptr;
    GenericData::UniqueId slotId;
    std::string slotName;
    bool isSystemSlot = false;
    // A mix source: it feeds a mix, has no priority and does not count as missing.
    bool isMix = false;
    // A mix source: the real class name of its configuration (MixGameMediaSource, MixSystemMediaSource); empty otherwise. Only in a full resolution.
    std::string configClass;
    // The name of the configuration the slot comes from (ScraperGameConfig, ScraperSystemConfig or the mix's configuration).
    std::string ownerName;
    // A mix source: the names of the mixes (MixImage) that use it, in the order found; empty for a slot that is not a mix source.
    std::vector<std::string> mixNames;
    MediaPriority priority = MediaPriority::Low;

    // The slot's media types, its own first, then those of its game media (or, for a system slot, system media) fallbacks, each once. A game slot
    // fills `gameTypes`, a system slot `systemTypes`. Only in a full resolution.
    std::vector<GameImageMediaType> gameTypes;
    std::vector<SystemImageMediaType> systemTypes;

    // The node the slot owns (identity by the config reference, never by media type), or null. At most one of the two is set.
    const ScraperGameMedia* gameNode = nullptr;
    const ScraperSystemMedia* systemNode = nullptr;

    Via via = Via::None;
    // The slot has an image: its node's file exists, or a fallback supplies one.
    bool resolved = false;
    // The file it resolves to (empty when none). A relative storage location is made absolute under <cacheRoot>/<system>/; an absolute one is
    // used in place.
    std::filesystem::path file;
    std::string storageLocation;
    // The slot's own node is locked (the user chose it): a scrape never replaces it.
    bool locked = false;
    // The node's own HasAlternatives flag.
    bool hasAlternativesFlag = false;
    // A game slot with an unlocked node of its own that has a file in the cache and no longer fits the slot's configuration (SlotConfigMatch: the media
    // type left the chain, or the source is no longer allowed). The slot still has its image (`resolved`, not missing); a scrape replaces it. Only in a
    // full resolution. `configMismatch` is the reason ("source ScreenScraper no longer allowed"). The user's own choices (locked, a file used in place)
    // never show it. A record pinned in the cache is not known here (the scrape keeps such an image).
    bool fitsConfig = true;
    std::string configMismatch;

    // --- display text (only in a full resolution) ---
    // The type name of what fills the slot ("Box Front"), "Static Image" for a static file; empty when nothing does.
    std::string actualTypeText;
    // "SlotName", "SlotName > Actual Type" when a fallback of another type filled it, "SlotName > Static Image"; a mix source then has " (input of Marquee
    // Mix)" (" +2" after the name when other mixes use it too; " (not used by a mix)" when none does); with " [OwnerName]" appended
    // only when another applicable slot would show the same label from another configuration.
    std::string label;
    // "ScreenScraper (US)", "LaunchBox", "Local"; empty when unresolved.
    std::string sourceText;
};

// A scraped node no slot owns (its ConfigRef is empty, or names a configuration that does not apply to the system any more).
struct ResolvedOrphan
{
    const ScraperGameMedia* gameNode = nullptr;
    const ScraperSystemMedia* systemNode = nullptr;
    std::filesystem::path file;
    bool exists = false;
    std::string typeText;
    std::string sourceText;
    bool locked = false;
};

// Everything a game (or a system) shows.
struct ResolvedSlots
{
    std::string systemId;
    std::filesystem::path cacheRoot;
    // The name the game's cache records are stored under (the ScraperGame's, else the game's own name); empty for a system.
    std::string cacheName;
    // The project's default source (ScraperConfig.DefaultSource): a slot whose own source is Any uses it, as a scrape does.
    ImageSource defaultSource = ImageSource::LaunchBoxFirst;
    std::vector<ResolvedSlot> slots;
    std::vector<ResolvedOrphan> orphans;
};

} // namespace RetroManager
