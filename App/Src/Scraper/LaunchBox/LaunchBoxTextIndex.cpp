#include "Scraper/LaunchBox/LaunchBoxTextIndex.h"

#include <algorithm>

namespace RetroManager
{

std::expected<std::shared_ptr<const LaunchBoxTextIndex>, GenericData::Error> LaunchBoxTextIndex::Create(Parts parts)
{
    using GenericData::Error;
    const auto inside = [&parts](const Ref& ref) { return static_cast<std::uint64_t>(ref.offset) + ref.length <= parts.pool.size(); };
    for (std::size_t i = 0; i < parts.records.size(); ++i)
    {
        const Record& record = parts.records[i];
        if (i > 0 && record.id <= parts.records[i - 1].id)
            return std::unexpected(Error("the LaunchBox text index has records out of order"));
        if (!inside(record.name) || !inside(record.overview) || !inside(record.releaseDate) || !inside(record.developer) || !inside(record.publisher) || !inside(record.genres))
            return std::unexpected(Error("the LaunchBox text index has a bad text record"));
    }
    return std::shared_ptr<const LaunchBoxTextIndex>(new LaunchBoxTextIndex(std::move(parts)));
}

bool LaunchBoxTextIndex::Find(std::int32_t databaseId, Entry& entry) const
{
    const auto found = std::lower_bound(m_parts.records.begin(), m_parts.records.end(), databaseId,
                                        [](const Record& record, std::int32_t id) { return record.id < id; });
    if (found == m_parts.records.end() || found->id != databaseId)
        return false;
    const std::string_view pool(m_parts.pool);
    const auto text = [&pool](const Ref& ref) { return pool.substr(ref.offset, ref.length); };
    entry.id = found->id;
    entry.name = text(found->name);
    entry.overview = text(found->overview);
    entry.releaseDate = text(found->releaseDate);
    entry.developer = text(found->developer);
    entry.publisher = text(found->publisher);
    entry.genres = text(found->genres);
    entry.communityRating = found->communityRating;
    entry.communityRatingCount = found->communityRatingCount;
    entry.maxPlayers = found->maxPlayers;
    return true;
}

} // namespace RetroManager
