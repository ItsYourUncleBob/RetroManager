#include "Scraper/Media/StoreAlternativeReader.h"

#include <cstdint>

#include "Scraper/Media/AlternativeSlotCheck.h"

namespace RetroManager
{

void StoreAlternativeReader::CacheRecords(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeRecord>& out)
{
    if (m_cache == nullptr)
        return;
    for (const MediaRecord* record : m_cache->RecordsForGameAndType(query.cacheId, query.cacheName, static_cast<std::int32_t>(type)))
        out.push_back({record->sourceUrl.text, record->crc.text, record->storageLocation.text, !record->isPeekedOnly && !record->storageLocation.text.empty()});
}

void StoreAlternativeReader::ScreenScraperCrcs(const AlternativeSlotQuery& query, std::string_view typeString, std::vector<std::string>& out)
{
    if (m_shards == nullptr)
        return;
    auto shard = m_shards->Shard(query.systemId);
    if (!shard)
        return;
    const ScreenScraperCacheGame* entry = (*shard)->Find(query.cacheName);
    if (entry == nullptr || !entry->found)
        return;
    for (const ScreenScraperCacheMedia& media : entry->medias)
        if (media.parent.text == "jeu" && media.type.text == typeString)
            out.push_back(media.crc.text);
}

void StoreAlternativeReader::LaunchBoxImages(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out)
{
    AlternativeSlotCheck::LaunchBoxOffers(m_launchBox, query, type, out);
}

} // namespace RetroManager
