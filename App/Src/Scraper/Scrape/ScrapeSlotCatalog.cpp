#include "Scraper/Scrape/ScrapeSlotCatalog.h"

#include <algorithm>
#include <unordered_set>

#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "GDItem.h"

namespace RetroManager
{

using GenericData::GDItem;

namespace
{

// The effective source of a layer: its own embedded source, else the one it refers to.
const GDItem* LayerSource(const MixLayer& layer)
{
    for (const auto& child : layer.Children())
        if (dynamic_cast<MixGameMediaSource*>(child.get()) != nullptr || dynamic_cast<MixSystemMediaSource*>(child.get()) != nullptr)
            return child.get();
    return dynamic_cast<const GDItem*>(layer.MediaConfig());
}

template <class SourceT>
void CollectLayerSources(const MixLayer& layer, std::vector<const SourceT*>& out, std::unordered_set<const SourceT*>& seen)
{
    if (const auto* source = dynamic_cast<const SourceT*>(LayerSource(layer)); source != nullptr && seen.insert(source).second)
        out.push_back(source);
    for (const auto& child : layer.Children())
        if (const auto* nested = dynamic_cast<const MixLayer*>(child.get()))
            CollectLayerSources<SourceT>(*nested, out, seen);
}

// Every source of type SourceT the mixes of one ScraperGameConfig need, level by level (the mix, then each of its fallback layouts), with the
// name of the mix configuration that needs it.
template <class SourceT>
void CollectMixSources(const ScraperGameConfig& gameConfig, std::vector<std::pair<const SourceT*, std::string>>& out, std::unordered_set<const SourceT*>& seen)
{
    for (const auto& child : gameConfig.Children())
    {
        const auto* mixConfig = dynamic_cast<const ScraperGameMixConfig*>(child.get());
        const MixImage* mix = mixConfig != nullptr ? mixConfig->Mix() : nullptr;
        if (mix == nullptr)
            continue;
        std::vector<const GDItem*> levels{mix};
        for (const auto& level : mix->Children())
            if (dynamic_cast<const MixImageFallback*>(level.get()) != nullptr)
                levels.push_back(level.get());
        std::vector<const SourceT*> found;
        for (const GDItem* level : levels)
            for (const auto& layer : level->Children())
                if (const auto* mixLayer = dynamic_cast<const MixLayer*>(layer.get()))
                    CollectLayerSources<SourceT>(*mixLayer, found, seen);
        for (const SourceT* source : found)
            out.emplace_back(source, std::string(mixConfig->Name()));
    }
}

} // namespace

std::vector<const ScraperSystemConfig*> ScrapeSlotCatalog::Configs(const ScraperConfig& config)
{
    std::vector<const ScraperSystemConfig*> configs;
    for (const auto& child : config.Children())
        if (const auto* systemConfig = dynamic_cast<const ScraperSystemConfig*>(child.get()))
            configs.push_back(systemConfig);
    return configs;
}

bool ScrapeSlotCatalog::Covers(const ScraperSystemConfig& config, std::string_view systemId)
{
    const auto& list = config.SpecificSystems();
    return list.empty() || std::find(list.begin(), list.end(), systemId) != list.end();
}

ScrapeSlotCatalog::SystemSlots ScrapeSlotCatalog::For(const std::vector<const ScraperSystemConfig*>& configs, std::string_view systemId)
{
    SystemSlots slots;
    std::vector<std::pair<const MixGameMediaSource*, std::string>> mixGame;
    std::vector<std::pair<const MixSystemMediaSource*, std::string>> mixSystem;
    std::unordered_set<const MixGameMediaSource*> seenGame;
    std::unordered_set<const MixSystemMediaSource*> seenSystem;
    for (const ScraperSystemConfig* systemConfig : configs)
    {
        if (!Covers(*systemConfig, systemId))
            continue;
        for (const auto& sub : systemConfig->Children())
        {
            if (const auto* gameConfig = dynamic_cast<const ScraperGameConfig*>(sub.get()))
            {
                for (const auto& slot : gameConfig->Children())
                    if (const auto* gameSlot = dynamic_cast<const ScraperGameMediaConfig*>(slot.get()))
                        slots.gameSlots.push_back({gameSlot, false, std::string(gameConfig->Name()), gameSlot->Priority()});
                CollectMixSources<MixGameMediaSource>(*gameConfig, mixGame, seenGame);
                CollectMixSources<MixSystemMediaSource>(*gameConfig, mixSystem, seenSystem);
            }
            else if (const auto* systemSlot = dynamic_cast<const ScraperSystemMediaConfig*>(sub.get()))
                slots.systemSlots.push_back({systemSlot, false, std::string(systemConfig->Name())});
        }
    }
    for (const auto& [source, owner] : mixGame)
        slots.gameSlots.push_back({source, true, owner, MediaPriority::Low});
    for (const auto& [source, owner] : mixSystem)
        slots.systemSlots.push_back({source, true, owner});
    return slots;
}

} // namespace RetroManager
