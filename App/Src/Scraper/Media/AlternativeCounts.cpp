#include "Scraper/Media/AlternativeCounts.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Media/AlternativeSlotCheck.h"
#include "Scraper/Media/AlternativeSlotQuery.h"
#include "Scraper/Media/StoreAlternativeReader.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

namespace RetroManager
{

namespace
{

// The source setting the scrape (and so the alternatives search) uses for a media type of the slot's chain: that of the first configuration with the
// type (the slot itself, then its fallbacks), as ScrapeSlotProcessor::FetchGameAlternatives takes the first candidate of each type. An Any is replaced by
// the project's default source, as the snapshot of a scrape does.
ImageSource SourceOfType(const ResolvedSlots& resolved, const ResolvedSlot& slot, GameImageMediaType type)
{
    const auto* config = dynamic_cast<const GameMediaSourceConfig*>(slot.config);
    if (config == nullptr)
        return SlotConfigMatch::Effective(ImageSource::Any, resolved.defaultSource);
    if (config->MediaType() == type)
        return SlotConfigMatch::Effective(config->Source(), resolved.defaultSource);
    for (const auto& child : config->Children())
        if (const auto* fallback = dynamic_cast<const GameMediaSourceConfig*>(child.get()); fallback != nullptr && fallback->MediaType() == type)
            return SlotConfigMatch::Effective(fallback->Source(), resolved.defaultSource);
    return SlotConfigMatch::Effective(ImageSource::Any, resolved.defaultSource);
}

} // namespace

AlternativeAvailability AlternativeCounts::ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    const RetroSystemInfo* info = m_table.Find(resolved.systemId);
    if (info == nullptr || slot.isSystemSlot)
        return {};

    AlternativeSlotQuery query;
    query.cacheId = info->cacheId;
    query.systemId = resolved.systemId;
    query.launchBoxNames = &info->launchBoxNames;
    query.isArcade = info->isArcade;
    query.cacheName = resolved.cacheName;
    query.gameName = game.Name();
    query.romPath = game.RomPath();
    // The picture the slot shows: its own node's, when its file is there. A fallback's image, a missing file or nothing: no candidate is "the current".
    if (slot.via == ResolvedSlot::Via::OwnNode && slot.resolved && slot.gameNode != nullptr)
    {
        query.currentUrl = slot.gameNode->SourceUrl();
        query.currentCrc = slot.gameNode->Crc();
        query.currentLocation = slot.storageLocation;
    }
    query.types.reserve(slot.gameTypes.size());
    for (const GameImageMediaType type : slot.gameTypes)
        query.types.push_back({type, SourceOfType(resolved, slot, type)});

    StoreAlternativeReader reader(m_cache, m_shards, m_launchBox);
    AlternativeAvailability availability = AlternativeSlotCheck::Evaluate(query, reader);
    // The node's flag is not a reason: it is written by a scrape and can be stale (an older rule, a legacy import, a cache that changed since).
    availability.nodeFlag = slot.hasAlternativesFlag;
    return availability;
}

AlternativeAvailability AlternativeCounts::ForSystemSlot(const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    AlternativeAvailability availability;
    const RetroSystemInfo* info = m_table.Find(resolved.systemId);
    if (info == nullptr || !slot.isSystemSlot || m_cache == nullptr)
        return availability;
    for (const SystemImageMediaType type : slot.systemTypes)
        if (m_cache->CountForSystemAndType(info->cacheId, static_cast<std::int32_t>(type)) > 1)
        {
            availability.cache = true;
            break;
        }
    availability.any = availability.cache;
    return availability;
}

} // namespace RetroManager
