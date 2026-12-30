#include "Scraper/Media/AlternativeCounts.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Media/AlternativeCandidates.h"
#include "Scraper/Scrape/ScrapeSourceOrder.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

namespace RetroManager
{

namespace
{

// The source setting the scrape (and so the alternatives search) uses for a media type of the slot's chain: that of the first configuration with the
// type (the slot itself, then its fallbacks), as ScrapeSlotProcessor::FetchGameAlternatives takes the first candidate of each type.
ImageSource SourceOfType(const ResolvedSlot& slot, GameImageMediaType type)
{
    const auto* config = dynamic_cast<const GameMediaSourceConfig*>(slot.config);
    if (config == nullptr)
        return ImageSource::Any;
    if (config->MediaType() == type)
        return config->Source();
    for (const auto& child : config->Children())
        if (const auto* fallback = dynamic_cast<const GameMediaSourceConfig*>(child.get()); fallback != nullptr && fallback->MediaType() == type)
            return fallback->Source();
    return ImageSource::Any;
}

bool Asks(ImageSource source, MediaSource wanted)
{
    for (const MediaSource asked : ScrapeSourceOrder::ForDimensionSearch(source))
        if (asked == wanted)
            return true;
    return false;
}

} // namespace

AlternativeAvailability AlternativeCounts::ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    AlternativeAvailability availability;
    const RetroSystemInfo* info = m_table.Find(resolved.systemId);
    if (info == nullptr || slot.isSystemSlot)
        return availability;
    availability.nodeFlag = slot.hasAlternativesFlag;

    // The picture the slot shows: its own node's, when its file is there. A fallback's image, a missing file or nothing: no candidate is "the current".
    std::string currentUrl;
    std::string currentCrc;
    std::string currentLocation;
    if (slot.via == ResolvedSlot::Via::OwnNode && slot.resolved && slot.gameNode != nullptr)
    {
        currentUrl = slot.gameNode->SourceUrl();
        currentCrc = slot.gameNode->Crc();
        currentLocation = slot.storageLocation;
    }
    AlternativeCandidates candidates(std::move(currentUrl), std::move(currentCrc));

    // What the Alternatives dialog lists: the cache's pictures, then what its search adds from ScreenScraper's answer and LaunchBox's index (each only
    // for a type whose source setting asks that source).
    if (m_cache != nullptr)
        for (const GameImageMediaType type : slot.gameTypes)
            for (const MediaRecord* record : m_cache->RecordsForGameAndType(info->cacheId, resolved.cacheName, static_cast<std::int32_t>(type)))
                // The record of the shown picture is the current one (by its storage location, as the dialog marks it), whatever its URL and CRC say.
                if (!record->isPeekedOnly && !record->storageLocation.text.empty() && (currentLocation.empty() || record->storageLocation.text != currentLocation) &&
                    candidates.Add(record->sourceUrl.text, record->crc.text))
                    availability.cache = true;

    if (m_shards != nullptr)
        if (auto shard = m_shards->Shard(resolved.systemId))
            if (const ScreenScraperCacheGame* entry = (*shard)->Find(resolved.cacheName); entry != nullptr && entry->found)
                for (const GameImageMediaType type : slot.gameTypes)
                {
                    if (!Asks(SourceOfType(slot, type), MediaSource::ScreenScraper))
                        continue;
                    for (const std::string_view wanted : ScreenScraperSystemMap::TypeStringsForGameMedia(type))
                        for (const ScreenScraperCacheMedia& media : entry->medias)
                            if (media.parent.text == "jeu" && media.type.text == wanted && candidates.Add({}, media.crc.text))
                                availability.screenScraper = true;
                }

    if (m_launchBox != nullptr)
        for (const GameImageMediaType type : slot.gameTypes)
        {
            if (!Asks(SourceOfType(slot, type), MediaSource::LaunchBox))
                continue;
            for (const LaunchBoxCandidate& found : m_launchBox->ResolveAll(LaunchBoxRequest::For(*info, game.Name(), game.RomPath(), type)))
                if (candidates.Add(found.url, found.crc))
                    availability.launchBox = true;
        }

    // The node's flag is not a reason: it is written by a scrape and can be stale (an older rule, a legacy import, a cache that changed since).
    availability.any = candidates.Any();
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
