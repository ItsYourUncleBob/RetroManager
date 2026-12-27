#include "Scraper/LaunchBox/LaunchBoxResolver.h"

#include <algorithm>

#include "Scraper/LaunchBox/LaunchBoxImageUrl.h"
#include "Scraper/LaunchBox/LaunchBoxMediaTypes.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/LaunchBox/LaunchBoxRegions.h"

namespace RetroManager
{

LaunchBoxResolver::LaunchBoxResolver(std::shared_ptr<const LaunchBoxImageIndex> index, std::vector<RegionEnum> globalRegionPriority)
    : m_index(std::move(index)), m_globalRegionPriority(std::move(globalRegionPriority))
{
}

std::int32_t LaunchBoxResolver::FindDatabaseId(const LaunchBoxRequest& request) const
{
    if (request.platformNames.empty())
        return 0;
    // The ROM name is the identity of an arcade game; the names that gamelists give diverge from LaunchBox's far more often.
    if (request.isArcade && !request.romBaseName.empty())
    {
        const std::int32_t id = m_index->FindArcadeRom(LaunchBoxNameKey::Lower(request.romBaseName));
        if (id != 0)
            return id;
    }
    const std::string normalised = LaunchBoxNameKey::Normalise(request.gameName);
    if (normalised.empty())
        return 0;
    for (const std::string& platform : request.platformNames)
    {
        const std::int32_t id = m_index->FindGame(platform, normalised);
        if (id != 0)
            return id;
    }
    return 0;
}

LaunchBoxCandidate LaunchBoxResolver::MakeCandidate(std::int32_t databaseId, const LaunchBoxImageIndex::Image& image) const
{
    LaunchBoxCandidate candidate;
    candidate.fileName = std::string(m_index->FileName(image));
    candidate.url = LaunchBoxImageUrl::Build(candidate.fileName);
    if ((image.flags & LaunchBoxImageIndex::HasCrcFlag) != 0)
        candidate.crc = std::to_string(image.crc);
    candidate.region = std::string(m_index->RegionName(image));
    candidate.databaseId = databaseId;
    candidate.typeName = std::string(m_index->TypeName(image));
    return candidate;
}

std::vector<RegionEnum> LaunchBoxResolver::RegionOrder(const LaunchBoxRequest& request) const
{
    return LaunchBoxRegions::EffectiveOrder(request.regionPriority.empty() ? m_globalRegionPriority : request.regionPriority);
}

std::vector<int> LaunchBoxResolver::WantedTypes(GameImageMediaType type) const
{
    std::vector<int> wanted;
    for (const std::string_view name : LaunchBoxMediaTypes::TypesFor(type))
    {
        const int number = m_index->FindType(name);
        if (number >= 0)
            wanted.push_back(number);
    }
    return wanted;
}

std::optional<LaunchBoxCandidate> LaunchBoxResolver::Resolve(const LaunchBoxRequest& request) const
{
    const std::int32_t id = FindDatabaseId(request);
    if (id == 0)
        return std::nullopt;
    const std::span<const LaunchBoxImageIndex::Image> images = m_index->ImagesOf(id);
    if (images.empty())
        return std::nullopt;
    const std::vector<RegionEnum> regions = RegionOrder(request);
    for (const int type : WantedTypes(request.mediaType))
    {
        for (const RegionEnum region : regions)
        {
            const LaunchBoxImageIndex::Image* last = nullptr;
            for (const LaunchBoxImageIndex::Image& image : images)
            {
                if (image.type == type && m_index->RegionMatches(image, region))
                    last = &image;
            }
            if (last != nullptr)
                return MakeCandidate(id, *last);
        }
        // No region matched: the last record of the type, of any region.
        const LaunchBoxImageIndex::Image* last = nullptr;
        for (const LaunchBoxImageIndex::Image& image : images)
        {
            if (image.type == type)
                last = &image;
        }
        if (last != nullptr)
            return MakeCandidate(id, *last);
    }
    return std::nullopt;
}

std::vector<LaunchBoxCandidate> LaunchBoxResolver::ResolveAll(const LaunchBoxRequest& request) const
{
    std::vector<LaunchBoxCandidate> all;
    const std::int32_t id = FindDatabaseId(request);
    if (id == 0)
        return all;
    const std::vector<int> wanted = WantedTypes(request.mediaType);
    if (wanted.empty())
        return all;
    for (const LaunchBoxImageIndex::Image& image : m_index->ImagesOf(id))
    {
        if (std::ranges::find(wanted, static_cast<int>(image.type)) != wanted.end())
            all.push_back(MakeCandidate(id, image));
    }
    return all;
}

std::vector<LaunchBoxCandidate> LaunchBoxResolver::Ranked(const LaunchBoxRequest& request) const
{
    std::vector<LaunchBoxCandidate> ranked;
    const std::int32_t id = FindDatabaseId(request);
    if (id == 0)
        return ranked;
    const std::span<const LaunchBoxImageIndex::Image> images = m_index->ImagesOf(id);
    const std::vector<RegionEnum> regions = RegionOrder(request);
    std::vector<bool> taken(images.size(), false);
    for (const int type : WantedTypes(request.mediaType))
    {
        // Each region in turn, the latest record first; then what no region matched, the latest first.
        for (const RegionEnum region : regions)
        {
            for (std::size_t i = images.size(); i-- > 0;)
            {
                if (!taken[i] && images[i].type == type && m_index->RegionMatches(images[i], region))
                {
                    taken[i] = true;
                    ranked.push_back(MakeCandidate(id, images[i]));
                }
            }
        }
        for (std::size_t i = images.size(); i-- > 0;)
        {
            if (!taken[i] && images[i].type == type)
            {
                taken[i] = true;
                ranked.push_back(MakeCandidate(id, images[i]));
            }
        }
    }
    return ranked;
}

} // namespace RetroManager
