#include "Scraper/Scrape/ScrapeSlotCatalog.h"

#include <algorithm>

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

// Every source the layer (and its nested layers) refers to, each time it does.
template <class SourceT>
void CollectLayerSources(const MixLayer& layer, std::vector<const SourceT*>& out)
{
    if (const auto* source = dynamic_cast<const SourceT*>(LayerSource(layer)); source != nullptr)
        out.push_back(source);
    for (const auto& child : layer.Children())
        if (const auto* nested = dynamic_cast<const MixLayer*>(child.get()))
            CollectLayerSources<SourceT>(*nested, out);
}

// One mix source a game configuration needs: once, with the name of the mix configuration that needs it first, and the names of all the mixes
// (MixImage) that use it, in the order they were found.
template <class SourceT>
struct MixUse
{
    const SourceT* source = nullptr;
    std::string owner;
    std::vector<std::string> mixes;
};

// Every source of type SourceT the mixes of one ScraperGameConfig need, level by level (the mix, then each of its fallback layouts).
template <class SourceT>
void CollectMixSources(const ScraperGameConfig& gameConfig, std::vector<MixUse<SourceT>>& out)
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
                    CollectLayerSources<SourceT>(*mixLayer, found);
        const std::string mixName(mix->Name());
        for (const SourceT* source : found)
        {
            const auto existing = std::find_if(out.begin(), out.end(), [source](const MixUse<SourceT>& use) { return use.source == source; });
            if (existing == out.end())
                out.push_back({source, std::string(mixConfig->Name()), {mixName}});
            else if (std::find(existing->mixes.begin(), existing->mixes.end(), mixName) == existing->mixes.end())
                existing->mixes.push_back(mixName);
        }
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
    std::vector<MixUse<MixGameMediaSource>> mixGame;
    std::vector<MixUse<MixSystemMediaSource>> mixSystem;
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
                for (const auto& slot : gameConfig->Children())
                    if (const auto* mixConfig = dynamic_cast<const ScraperGameMixConfig*>(slot.get()))
                        slots.mixConfigs.push_back(mixConfig);
                CollectMixSources<MixGameMediaSource>(*gameConfig, mixGame);
                CollectMixSources<MixSystemMediaSource>(*gameConfig, mixSystem);
            }
            else if (const auto* systemSlot = dynamic_cast<const ScraperSystemMediaConfig*>(sub.get()))
                slots.systemSlots.push_back({systemSlot, false, std::string(systemConfig->Name())});
        }
    }
    for (const auto& use : mixGame)
        slots.gameSlots.push_back({use.source, true, use.owner, MediaPriority::Low, use.mixes});
    for (const auto& use : mixSystem)
        slots.systemSlots.push_back({use.source, true, use.owner, use.mixes});
    return slots;
}

} // namespace RetroManager
