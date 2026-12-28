#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace GenericData
{
class GDItem;
}

namespace RetroManager
{

class GameMediaSourceConfig;
class ScraperConfig;
class ScraperGameMixConfig;
class ScraperSystemConfig;
class SystemMediaSourceConfig;

// Which slots the configuration gives a system: the one place that knows how the scraper configuration is walked (the snapshot builder, the
// slot resolver and the missing-media index all use it, so they always agree on what a slot is). Main thread, reads the model, changes nothing.
//
// A slot is a ScraperGameMediaConfig of a ScraperGameConfig of a ScraperSystemConfig that covers the system (SpecificSystems empty covers all),
// or a MixGameMediaSource a mix of such a ScraperGameConfig needs (the layer's own embedded source, else the one it refers to; every
// MixImageFallback level counts; one source once). System slots are the ScraperSystemMediaConfigs and the MixSystemMediaSources likewise.
class ScrapeSlotCatalog
{
public:
    ScrapeSlotCatalog() = delete;

    struct GameSlot
    {
        const GameMediaSourceConfig* config = nullptr;
        // A MixGameMediaSource (feeds a mix, has no priority and does not count as missing) rather than a ScraperGameMediaConfig.
        bool isMix = false;
        // The name of what the slot comes from: its ScraperGameConfig, or the ScraperGameMixConfig of the mix that needs it.
        std::string ownerName;
        // Of a ScraperGameMediaConfig; Low for a mix source.
        MediaPriority priority = MediaPriority::Low;
        // A mix source: the names of the mixes (MixImage) that use it, in the order they were found (never empty for a slot of the catalog).
        std::vector<std::string> mixNames;
    };

    struct SystemSlot
    {
        const SystemMediaSourceConfig* config = nullptr;
        bool isMix = false;
        std::string ownerName;
        std::vector<std::string> mixNames;
    };

    struct SystemSlots
    {
        // Configured slots first, then mix sources, each in configuration order.
        std::vector<GameSlot> gameSlots;
        std::vector<SystemSlot> systemSlots;
        // The ScraperGameMixConfigs of the ScraperGameConfigs that cover the system, in configuration order (what a mix output is generated for).
        std::vector<const ScraperGameMixConfig*> mixConfigs;
    };

    // The ScraperSystemConfigs of the project's ScraperConfig, in order.
    [[nodiscard]] static std::vector<const ScraperSystemConfig*> Configs(const ScraperConfig& config);
    // The slots every configuration that covers `systemId` gives it.
    [[nodiscard]] static SystemSlots For(const std::vector<const ScraperSystemConfig*>& configs, std::string_view systemId);
    // True when the configuration covers the system.
    [[nodiscard]] static bool Covers(const ScraperSystemConfig& config, std::string_view systemId);
};

} // namespace RetroManager
