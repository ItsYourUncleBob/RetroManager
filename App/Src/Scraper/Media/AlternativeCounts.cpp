#include "Scraper/Media/AlternativeCounts.h"

#include <algorithm>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/LaunchBox/LaunchBoxRequest.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemMap.h"

namespace RetroManager
{

AlternativeAvailability AlternativeCounts::ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    AlternativeAvailability availability;
    const RetroSystemInfo* info = m_table.Find(resolved.systemId);
    if (info == nullptr || slot.isSystemSlot)
        return availability;
    availability.nodeFlag = slot.hasAlternativesFlag;

    if (m_cache != nullptr)
        for (const GameImageMediaType type : slot.gameTypes)
            if (m_cache->CountForGameAndType(info->cacheId, resolved.cacheName, static_cast<std::int32_t>(type)) > 1)
            {
                availability.cache = true;
                break;
            }

    if (m_shards != nullptr)
        if (auto shard = m_shards->Shard(resolved.systemId))
            if (const ScreenScraperCacheGame* entry = (*shard)->Find(resolved.cacheName); entry != nullptr && entry->found)
                for (const GameImageMediaType type : slot.gameTypes)
                {
                    for (const std::string_view wanted : ScreenScraperSystemMap::TypeStringsForGameMedia(type))
                        for (const ScreenScraperCacheMedia& media : entry->medias)
                            if (media.parent.text == "jeu" && media.type.text == wanted)
                                availability.screenScraper = true;
                    if (availability.screenScraper)
                        break;
                }

    if (m_launchBox != nullptr)
        for (const GameImageMediaType type : slot.gameTypes)
            if (m_launchBox->ResolveAll(LaunchBoxRequest::For(*info, game.Name(), game.RomPath(), type)).size() > 1)
            {
                availability.launchBox = true;
                break;
            }

    availability.any = availability.nodeFlag || availability.cache || availability.screenScraper || availability.launchBox;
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
