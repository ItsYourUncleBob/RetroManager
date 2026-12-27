#include "Scraper/Cache/ScreenScraperCacheStore.h"

#include <algorithm>

#include "Scraper/Cache/ScrapeCachePaths.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;

ScreenScraperCacheStore::ScreenScraperCacheStore(std::filesystem::path cacheRoot) : m_cacheRoot(std::move(cacheRoot))
{
}

std::expected<ScreenScraperShard*, Error> ScreenScraperCacheStore::Shard(std::string_view systemId)
{
    const std::string key(systemId);
    auto found = m_shards.find(key);
    if (found == m_shards.end())
    {
        auto shard = std::make_unique<ScreenScraperShard>(ScrapeCachePaths::ScreenScraperFile(m_cacheRoot, systemId));
        // A failed load is kept in the shard: it stays in the map so that its refusal to save is not lost.
        (void)shard->Load();
        found = m_shards.emplace(key, std::move(shard)).first;
    }
    if (const Error* error = found->second->LoadError())
        return std::unexpected(*error);
    return found->second.get();
}

bool ScreenScraperCacheStore::IsAnyDirty() const
{
    return std::any_of(m_shards.begin(), m_shards.end(), [](const auto& item) { return item.second->IsDirty(); });
}

std::expected<void, Error> ScreenScraperCacheStore::SaveDirtyShards()
{
    for (auto& [id, shard] : m_shards)
        if (shard->IsDirty())
            if (std::expected<void, Error> saved = shard->Save(); !saved)
                return saved;
    return {};
}

std::vector<std::string> ScreenScraperCacheStore::SystemIdsOnDisk() const
{
    std::vector<std::string> ids;
    std::error_code code;
    for (std::filesystem::directory_iterator it(ScrapeCachePaths::ScreenScraperFolder(m_cacheRoot), code), end; !code && it != end; it.increment(code))
        if (it->is_regular_file(code) && it->path().extension() == L".dat")
            ids.push_back(GenericData::StringUtil::FromWide(it->path().stem().wstring()));
    std::sort(ids.begin(), ids.end());
    return ids;
}

} // namespace RetroManager
