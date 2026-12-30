#include "Scraper/Scrape/ScrapeCacheAccess.h"

#include <algorithm>
#include <format>
#include <fstream>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Scrape/SlotConfigMatch.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

bool FileExists(const std::filesystem::path& file)
{
    std::error_code ec;
    return !file.empty() && std::filesystem::is_regular_file(file, ec);
}

} // namespace

ScrapeCacheAccess::ScrapeCacheAccess(std::filesystem::path cacheRoot, MediaCacheStore& media, ScreenScraperCacheStore& screenScraper, Settings settings)
    : m_root(std::move(cacheRoot)), m_media(media), m_screenScraper(screenScraper), m_settings(settings), m_lastSave(std::chrono::steady_clock::now())
{
}

std::filesystem::path ScrapeCacheAccess::FileOf(std::string_view systemId, std::string_view location) const
{
    return ScrapeCachePaths::ResolveStorageLocation(m_root, systemId, location);
}

void ScrapeCacheAccess::Changed()
{
    ++m_changesSinceSave;
    const auto elapsed = std::chrono::steady_clock::now() - m_lastSave;
    if (m_changesSinceSave >= m_settings.saveEveryChanges || elapsed >= std::chrono::seconds(m_settings.saveEverySeconds))
        SaveLocked();
}

void ScrapeCacheAccess::SaveLocked()
{
    m_lastSave = std::chrono::steady_clock::now();
    m_changesSinceSave = 0;
    if (auto saved = m_media.SaveIfDirty(); !saved && !m_saveError)
        m_saveError = saved.error();
    if (auto saved = m_screenScraper.SaveDirtyShards(); !saved && !m_saveError)
        m_saveError = saved.error();
}

std::optional<MediaRecord> ScrapeCacheAccess::SeedFrom(const std::vector<const MediaRecord*>& records, std::int32_t slotType, bool system, std::string_view systemId,
                                                       int& removedStale, std::vector<std::string>& notes, std::optional<ImageSource> allowedBy)
{
    // The preferred record first, then the oldest; peeked-only records have no file.
    std::vector<const MediaRecord*> ordered;
    for (const MediaRecord* record : records)
        if (!record->isPeekedOnly && !record->storageLocation.text.empty())
        {
            const bool pinned = system ? record->IsPreferredForSystem(slotType) : record->IsPreferredFor(slotType);
            // A local file has no source to judge; the others must be allowed by the candidate's setting.
            const MediaSource source = record->Source();
            const bool judged = source == MediaSource::ScreenScraper || source == MediaSource::LaunchBox || source == MediaSource::Pixelcade;
            if (allowedBy && judged && !pinned && !SlotConfigMatch::Allows(*allowedBy, source))
                continue;
            ordered.push_back(record);
        }
    std::stable_sort(ordered.begin(), ordered.end(), [&](const MediaRecord* a, const MediaRecord* b) {
        const bool pa = system ? a->IsPreferredForSystem(slotType) : a->IsPreferredFor(slotType);
        const bool pb = system ? b->IsPreferredForSystem(slotType) : b->IsPreferredFor(slotType);
        if (pa != pb)
            return pa;
        return a->id < b->id;
    });
    std::vector<std::uint64_t> stale;
    std::optional<MediaRecord> found;
    for (const MediaRecord* record : ordered)
    {
        const std::filesystem::path file = FileOf(systemId, record->storageLocation.text);
        if (FileExists(file))
        {
            found = *record;
            break;
        }
        if (ScrapeCachePaths::IsAbsoluteLocation(record->storageLocation.text))
            notes.push_back(std::format("the file '{}' of a cache record is missing; the record is kept", record->storageLocation.text));
        else
            stale.push_back(record->id);
    }
    for (const std::uint64_t id : stale)
        if (m_media.RemoveRecord(id))
        {
            ++removedStale;
            Changed();
        }
    return found;
}

std::optional<MediaRecord> ScrapeCacheAccess::FindSeed(std::int32_t platform, std::string_view gameName, std::int32_t mediaType, std::string_view systemId,
                                                       int& removedStale, std::vector<std::string>& notes, std::optional<ImageSource> allowedBy)
{
    const std::scoped_lock lock(m_mutex);
    std::vector<const MediaRecord*> records;
    for (const MediaRecord* record : m_media.RecordsForGameAndType(platform, gameName, mediaType))
        if (!record->isSystemMedia)
            records.push_back(record);
    return SeedFrom(records, mediaType, false, systemId, removedStale, notes, allowedBy);
}

std::optional<MediaRecord> ScrapeCacheAccess::FindSystemSeed(std::int32_t platform, std::int32_t systemMediaType, std::string_view systemId, int& removedStale,
                                                             std::vector<std::string>& notes)
{
    const std::scoped_lock lock(m_mutex);
    return SeedFrom(m_media.RecordsForSystemAndType(platform, systemMediaType), systemMediaType, true, systemId, removedStale, notes);
}

std::optional<MediaRecord> ScrapeCacheAccess::FindHit(std::string_view url, std::string_view crc, std::int32_t platform, std::string_view systemId,
                                                      int& removedStale, std::vector<std::string>& notes)
{
    const std::scoped_lock lock(m_mutex);
    // A record whose file is gone is removed, then the search goes on (bounded: each pass removes one record).
    for (int pass = 0; pass < 8; ++pass)
    {
        const MediaRecord* hit = m_media.FindByUrlOrCrc(url, crc, platform, false);
        if (hit == nullptr)
            return std::nullopt;
        if (FileExists(FileOf(systemId, hit->storageLocation.text)))
            return *hit;
        if (ScrapeCachePaths::IsAbsoluteLocation(hit->storageLocation.text))
        {
            notes.push_back(std::format("the file '{}' of a cache record is missing; the record is kept", hit->storageLocation.text));
            return std::nullopt;
        }
        if (m_media.RemoveRecord(hit->id))
        {
            ++removedStale;
            Changed();
        }
        else
            return std::nullopt;
    }
    return std::nullopt;
}

std::optional<MediaRecord> ScrapeCacheAccess::FindOwnHit(std::string_view url, std::string_view crc, std::int32_t platform, std::string_view gameName,
                                                         std::int32_t mediaType, std::string_view systemId)
{
    const std::scoped_lock lock(m_mutex);
    for (const MediaRecord* record : m_media.RecordsForGameAndType(platform, gameName, mediaType))
    {
        if (record->isPeekedOnly || record->isSystemMedia)
            continue;
        if (!((!url.empty() && record->sourceUrl.text == url) || (!crc.empty() && record->crc.text == crc)))
            continue;
        if (FileExists(FileOf(systemId, record->storageLocation.text)))
            return *record;
    }
    return std::nullopt;
}

std::optional<std::pair<int, int>> ScrapeCacheAccess::FindKnownSize(std::string_view url, std::string_view crc, std::int32_t platform)
{
    const std::scoped_lock lock(m_mutex);
    const MediaRecord* record = m_media.FindByUrlOrCrc(url, crc, platform, true);
    if (record == nullptr || record->imageWidth <= 0 || record->imageHeight <= 0)
        return std::nullopt;
    return std::make_pair(record->imageWidth, record->imageHeight);
}

bool ScrapeCacheAccess::IsPinned(std::int32_t platform, std::string_view gameName, std::int32_t slotType)
{
    const std::scoped_lock lock(m_mutex);
    for (const MediaRecord* record : m_media.RecordsForGame(platform, gameName))
        if (!record->isSystemMedia && record->IsPreferredFor(slotType))
            return true;
    return false;
}

int ScrapeCacheAccess::CountForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType)
{
    const std::scoped_lock lock(m_mutex);
    return m_media.CountForGameAndType(platform, gameName, mediaType);
}

std::optional<ScreenScraperCacheGame> ScrapeCacheAccess::FindShardEntry(std::string_view systemId, std::string_view gameName)
{
    const std::scoped_lock lock(m_mutex);
    auto shard = m_screenScraper.Shard(systemId);
    if (!shard)
        return std::nullopt;
    const ScreenScraperCacheGame* entry = (*shard)->Find(gameName);
    if (entry == nullptr)
        return std::nullopt;
    return *entry;
}

std::vector<MediaRecord> ScrapeCacheAccess::RecordsForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType)
{
    const std::scoped_lock lock(m_mutex);
    std::vector<MediaRecord> records;
    for (const MediaRecord* record : m_media.RecordsForGameAndType(platform, gameName, mediaType))
        records.push_back(*record);
    return records;
}

std::vector<std::string> ScrapeCacheAccess::ShardMediaCrcs(std::string_view systemId, std::string_view gameName, std::string_view typeString)
{
    const std::scoped_lock lock(m_mutex);
    std::vector<std::string> crcs;
    auto shard = m_screenScraper.Shard(systemId);
    if (!shard)
        return crcs;
    const ScreenScraperCacheGame* entry = (*shard)->Find(gameName);
    if (entry == nullptr || !entry->found)
        return crcs;
    for (const ScreenScraperCacheMedia& media : entry->medias)
        if (media.parent.text == "jeu" && media.type.text == typeString)
            crcs.push_back(media.crc.text);
    return crcs;
}

std::string ScrapeCacheAccess::ReserveLocation(std::string_view systemId, std::string_view folderName, std::string_view typeName, std::string_view extension)
{
    const std::scoped_lock lock(m_mutex);
    const std::filesystem::path systemFolder = ScrapeCachePaths::SystemFolder(m_root, systemId);
    const std::string location = ScrapeCachePaths::AllocateStorageLocation(systemFolder, folderName, typeName, extension);
    const std::filesystem::path file = FileOf(systemId, location);
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec)
        return {};
    std::ofstream placeholder(file, std::ios::binary | std::ios::trunc);
    if (!placeholder)
        return {};
    return location;
}

std::expected<void, Error> ScrapeCacheAccess::WriteReserved(std::string_view systemId, std::string_view location, std::string_view bytes)
{
    auto written = CacheFileIo::WriteAtomic(FileOf(systemId, location), bytes);
    if (written)
    {
        const std::scoped_lock lock(m_mutex);
        ++m_filesWritten;
    }
    return written;
}

void ScrapeCacheAccess::Release(std::string_view systemId, std::string_view location)
{
    const std::scoped_lock lock(m_mutex);
    std::error_code ec;
    std::filesystem::remove(FileOf(systemId, location), ec);
}

MediaRecord ScrapeCacheAccess::AddRecord(MediaRecord record)
{
    const std::scoped_lock lock(m_mutex);
    // The peek of this very image is replaced by the real record.
    if (!record.isPeekedOnly)
        for (int pass = 0; pass < 8; ++pass)
        {
            const MediaRecord* peeked = m_media.FindByUrlOrCrc(record.sourceUrl.text, record.crc.text, record.platform, true);
            if (peeked == nullptr || !peeked->isPeekedOnly)
                break;
            m_media.RemoveRecord(peeked->id);
        }
    const std::uint64_t id = m_media.AddRecord(record);
    ++m_recordsAdded;
    Changed();
    const MediaRecord* stored = m_media.GetRecord(id);
    return stored != nullptr ? *stored : record;
}

bool ScrapeCacheAccess::AddPeeked(MediaRecord record)
{
    const std::scoped_lock lock(m_mutex);
    record.isPeekedOnly = true;
    const bool added = m_media.AddPeekedIfUnknown(record).has_value();
    if (added)
        Changed();
    return added;
}

void ScrapeCacheAccess::StoreShardEntry(std::string_view systemId, ScreenScraperCacheGame entry)
{
    const std::scoped_lock lock(m_mutex);
    auto shard = m_screenScraper.Shard(systemId);
    if (!shard)
        return;
    (*shard)->ReplaceEntry(std::move(entry));
    Changed();
}

std::expected<void, Error> ScrapeCacheAccess::SaveAll()
{
    const std::scoped_lock lock(m_mutex);
    SaveLocked();
    if (m_saveError)
    {
        Error error = *m_saveError;
        m_saveError.reset();
        return std::unexpected(std::move(error));
    }
    return {};
}

void ScrapeCacheAccess::SaveIfDue()
{
    const std::scoped_lock lock(m_mutex);
    const auto elapsed = std::chrono::steady_clock::now() - m_lastSave;
    if (m_changesSinceSave > 0 && elapsed >= std::chrono::seconds(m_settings.saveEverySeconds))
        SaveLocked();
}

std::size_t ScrapeCacheAccess::FilesWritten() const
{
    const std::scoped_lock lock(m_mutex);
    return m_filesWritten;
}

std::size_t ScrapeCacheAccess::RecordsAdded() const
{
    const std::scoped_lock lock(m_mutex);
    return m_recordsAdded;
}

} // namespace RetroManager
