#include "Scraper/Scrape/RunAlternativeReader.h"

#include <cstdint>

#include "Scraper/Media/AlternativeSlotCheck.h"

namespace RetroManager
{

void RunAlternativeReader::CacheRecords(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeRecord>& out)
{
    for (const MediaRecord& record : m_cache.RecordsForGameAndType(query.cacheId, query.cacheName, static_cast<std::int32_t>(type)))
        out.push_back({record.sourceUrl.text, record.crc.text, record.storageLocation.text, !record.isPeekedOnly && !record.storageLocation.text.empty()});
}

void RunAlternativeReader::ScreenScraperCrcs(const AlternativeSlotQuery& query, std::string_view typeString, std::vector<std::string>& out)
{
    for (std::string& crc : m_cache.ShardMediaCrcs(query.systemId, query.cacheName, typeString))
        out.push_back(std::move(crc));
}

void RunAlternativeReader::LaunchBoxImages(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out)
{
    AlternativeSlotCheck::LaunchBoxOffers(m_launchBox, query, type, out);
}

} // namespace RetroManager
