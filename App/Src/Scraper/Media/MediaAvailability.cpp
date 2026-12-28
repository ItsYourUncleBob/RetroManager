#include "Scraper/Media/MediaAvailability.h"

#include "Log.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"

namespace RetroManager
{

void MediaAvailability::Reset(std::filesystem::path cacheRoot, std::vector<RegionEnum> regions)
{
    m_root = std::move(cacheRoot);
    m_regions = std::move(regions);
    m_loaded = false;
    m_cache.reset();
    m_shards.reset();
    m_launchBox.reset();
}

void MediaAvailability::EnsureLoaded()
{
    if (m_loaded)
        return;
    m_loaded = true;
    std::error_code ec;
    if (m_root.empty() || !std::filesystem::is_directory(m_root, ec))
        return;
    auto cache = std::make_unique<MediaCacheStore>(m_root);
    ++m_loads;
    if (const auto loaded = cache->Load(); loaded)
        m_cache = std::move(cache);
    else
        GenericData::Log::Warning() << "The media cache could not be read for the alternatives marks: " << loaded.error().Message();
    m_shards = std::make_unique<ScreenScraperCacheStore>(m_root);
    const std::filesystem::path folder = LaunchBoxFiles::FolderOf(m_root);
    if (LaunchBoxFiles::StatusOf(folder).usable)
    {
        auto index = LaunchBoxImageIndexStore::Get(folder, LaunchBoxImageIndexStore::IndexFileOf(folder), nullptr, nullptr);
        if (index)
            m_launchBox = std::make_unique<LaunchBoxResolver>(index->index, m_regions);
    }
}

const MediaCacheStore* MediaAvailability::Cache()
{
    EnsureLoaded();
    return m_cache.get();
}

AlternativeAvailability MediaAvailability::ForGameSlot(const RetroGame& game, const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    EnsureLoaded();
    AlternativeCounts counts(m_table, m_cache.get(), m_shards.get(), m_launchBox.get());
    return counts.ForGameSlot(game, resolved, slot);
}

AlternativeAvailability MediaAvailability::ForSystemSlot(const ResolvedSlots& resolved, const ResolvedSlot& slot)
{
    EnsureLoaded();
    AlternativeCounts counts(m_table, m_cache.get(), m_shards.get(), m_launchBox.get());
    return counts.ForSystemSlot(resolved, slot);
}

} // namespace RetroManager
