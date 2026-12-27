#include "Scraper/Cache/MediaCacheStore.h"

#include <algorithm>
#include <format>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/QtStreamReader.h"
#include "Scraper/Cache/QtStreamWriter.h"
#include "Scraper/Cache/ScrapeCachePaths.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

// The smallest record (version 1): i32, 7 strings, i32 x2, u64, i32 x2, bool.
constexpr std::size_t MinimumRecordBytes = 4 + 4 + 4 + 4 + 6 * 4 + 8 + 4 + 4 + 1;

void EraseId(std::vector<std::uint64_t>& ids, std::uint64_t id)
{
    ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
}

template <class Map, class Key>
void EraseFromIndex(Map& index, const Key& key, std::uint64_t id)
{
    const auto found = index.find(key);
    if (found == index.end())
        return;
    EraseId(found->second, id);
    if (found->second.empty())
        index.erase(found);
}

} // namespace

MediaCacheStore::MediaCacheStore(std::filesystem::path cacheRoot) : m_cacheRoot(std::move(cacheRoot))
{
}

std::filesystem::path MediaCacheStore::FilePath() const
{
    return ScrapeCachePaths::MediaCacheFile(m_cacheRoot);
}

void MediaCacheStore::Clear()
{
    m_records.clear();
    m_byGame.clear();
    m_byUrl.clear();
    m_byCrc.clear();
    m_bySystemPlatform.clear();
    m_nextId = 1;
    m_loadedVersion = 0;
    m_dirty = false;
}

std::expected<void, Error> MediaCacheStore::Load()
{
    Clear();
    m_loadError.reset();
    const std::filesystem::path path = FilePath();
    std::error_code code;
    if (!std::filesystem::exists(path, code))
        return {};
    std::expected<std::string, Error> bytes = CacheFileIo::ReadAll(path);
    if (!bytes)
    {
        m_loadError = bytes.error();
        return std::unexpected(bytes.error());
    }
    return LoadFromBytes(*bytes, path.generic_string());
}

std::expected<void, Error> MediaCacheStore::LoadFromBytes(std::string_view bytes, std::string_view fileLabel)
{
    Clear();
    m_loadError.reset();
    QtStreamReader reader(bytes);
    const std::uint32_t magic = reader.ReadU32();
    const std::uint32_t version = reader.ReadU32();
    std::string problem;
    if (!reader.Ok())
        problem = "the file is too short to be a media cache";
    else if (magic != Magic)
        problem = std::format("the file is not a media cache (magic 0x{:08X}, expected 0x{:08X})", magic, Magic);
    else if (version < 1 || version > CurrentVersion)
        problem = std::format("the media cache is version {}, this program reads versions 1 to {}", version, CurrentVersion);

    std::vector<MediaRecord> records;
    if (problem.empty())
    {
        const std::uint32_t count = reader.ReadCount(MinimumRecordBytes);
        records.reserve(count);
        for (std::uint32_t i = 0; i < count && reader.Ok(); ++i)
        {
            MediaRecord record;
            record.platform = reader.ReadI32();
            record.gameName = reader.ReadString();
            record.mediaType = reader.ReadI32();
            record.source = reader.ReadI32();
            record.sourceUrl = reader.ReadString();
            record.crc = reader.ReadString();
            record.md5 = reader.ReadString();
            record.sha1 = reader.ReadString();
            record.region = reader.ReadString();
            record.storageLocation = reader.ReadString();
            record.fileSize = reader.ReadU64();
            record.imageWidth = reader.ReadI32();
            record.imageHeight = reader.ReadI32();
            const bool oldPreferredFlag = reader.ReadBool();
            if (version >= 2)
            {
                record.isSystemMedia = reader.ReadBool();
                record.systemMediaType = reader.ReadI32();
            }
            if (version >= 3)
                record.isPeekedOnly = reader.ReadBool();
            if (version >= 4)
            {
                const std::uint32_t gameTypes = reader.ReadCount(4);
                for (std::uint32_t j = 0; j < gameTypes && reader.Ok(); ++j)
                    record.preferredForTypes.push_back(reader.ReadI32());
                const std::uint32_t systemTypes = reader.ReadCount(4);
                for (std::uint32_t j = 0; j < systemTypes && reader.Ok(); ++j)
                    record.preferredForSystemTypes.push_back(reader.ReadI32());
            }
            else if (oldPreferredFlag)
            {
                // Versions before 4 had one flag: preferred for the record's own type.
                if (record.isSystemMedia)
                    record.preferredForSystemTypes.push_back(record.systemMediaType);
                else
                    record.preferredForTypes.push_back(record.mediaType);
            }
            if (reader.Ok())
                records.push_back(std::move(record));
        }
        if (reader.Ok() && !reader.AtEnd())
            reader.Fail(std::format("{} unexpected byte(s) after the last record", reader.Remaining()));
        if (!reader.Ok())
            problem = std::string(reader.Status().error().Message());
    }

    if (!problem.empty())
    {
        Error error(std::format("Cannot read the media cache '{}': {}. It is left untouched and will not be overwritten.", fileLabel, problem));
        m_loadError = error;
        return std::unexpected(std::move(error));
    }

    for (MediaRecord& record : records)
    {
        record.id = m_nextId++;
        IndexRecord(record);
        const std::uint64_t id = record.id;
        m_records.emplace_hint(m_records.end(), id, std::move(record));
    }
    m_loadedVersion = version;
    return {};
}

std::string MediaCacheStore::Serialize() const
{
    QtStreamWriter writer;
    writer.Reserve(m_records.size() * 160 + 12);
    writer.WriteU32(Magic);
    writer.WriteU32(CurrentVersion);
    writer.WriteCount(m_records.size());
    for (const auto& [id, record] : m_records)
    {
        writer.WriteI32(record.platform);
        writer.WriteString(record.gameName);
        writer.WriteI32(record.mediaType);
        writer.WriteI32(record.source);
        writer.WriteString(record.sourceUrl);
        writer.WriteString(record.crc);
        writer.WriteString(record.md5);
        writer.WriteString(record.sha1);
        writer.WriteString(record.region);
        writer.WriteString(record.storageLocation);
        writer.WriteU64(record.fileSize);
        writer.WriteI32(record.imageWidth);
        writer.WriteI32(record.imageHeight);
        // Kept for a reader of an older version; this version reads the two lists below.
        writer.WriteBool(record.IsPreferredAny());
        writer.WriteBool(record.isSystemMedia);
        writer.WriteI32(record.systemMediaType);
        writer.WriteBool(record.isPeekedOnly);
        writer.WriteCount(record.preferredForTypes.size());
        for (const std::int32_t type : record.preferredForTypes)
            writer.WriteI32(type);
        writer.WriteCount(record.preferredForSystemTypes.size());
        for (const std::int32_t type : record.preferredForSystemTypes)
            writer.WriteI32(type);
    }
    return writer.TakeBytes();
}

std::expected<void, Error> MediaCacheStore::Save()
{
    const std::filesystem::path path = FilePath();
    if (m_loadError)
        return std::unexpected(Error(std::format("Refusing to save '{}': it could not be read ({}) and is not overwritten.", path.generic_string(),
                                                 m_loadError->Message()),
                                     path));
    std::expected<void, Error> written = CacheFileIo::WriteAtomic(path, Serialize());
    if (!written)
        return written;
    m_dirty = false;
    return {};
}

std::expected<void, Error> MediaCacheStore::SaveIfDirty()
{
    if (!m_dirty)
        return {};
    return Save();
}

std::string MediaCacheStore::GameKey(std::int32_t platform, std::string_view gameName)
{
    return std::format("{}|{}", platform, gameName);
}

void MediaCacheStore::IndexRecord(const MediaRecord& record)
{
    m_byGame[GameKey(record.platform, record.gameName.text)].push_back(record.id);
    if (record.isSystemMedia)
        m_bySystemPlatform[record.platform].push_back(record.id);
    if (!record.sourceUrl.text.empty())
        m_byUrl[record.sourceUrl.text].push_back(record.id);
    if (!record.crc.text.empty())
        m_byCrc[record.crc.text].push_back(record.id);
}

void MediaCacheStore::UnindexRecord(const MediaRecord& record)
{
    EraseFromIndex(m_byGame, GameKey(record.platform, record.gameName.text), record.id);
    if (record.isSystemMedia)
        EraseFromIndex(m_bySystemPlatform, record.platform, record.id);
    if (!record.sourceUrl.text.empty())
        EraseFromIndex(m_byUrl, record.sourceUrl.text, record.id);
    if (!record.crc.text.empty())
        EraseFromIndex(m_byCrc, record.crc.text, record.id);
}

MediaRecord* MediaCacheStore::Mutable(std::uint64_t id)
{
    const auto found = m_records.find(id);
    return found == m_records.end() ? nullptr : &found->second;
}

std::uint64_t MediaCacheStore::AddRecord(const MediaRecord& record)
{
    MediaRecord added = record;
    added.id = m_nextId++;
    IndexRecord(added);
    const std::uint64_t id = added.id;
    m_records.emplace_hint(m_records.end(), id, std::move(added));
    m_dirty = true;
    return id;
}

std::optional<std::uint64_t> MediaCacheStore::AddPeekedIfUnknown(const MediaRecord& record)
{
    if (FindByUrlOrCrc(record.sourceUrl.text, record.crc.text, record.platform) != nullptr)
        return std::nullopt;
    MediaRecord peeked = record;
    peeked.isPeekedOnly = true;
    peeked.storageLocation = CacheString();
    peeked.fileSize = 0;
    return AddRecord(peeked);
}

const MediaRecord* MediaCacheStore::GetRecord(std::uint64_t id) const
{
    const auto found = m_records.find(id);
    return found == m_records.end() ? nullptr : &found->second;
}

std::vector<const MediaRecord*> MediaCacheStore::RecordsForGame(std::int32_t platform, std::string_view gameName) const
{
    std::vector<const MediaRecord*> result;
    const auto found = m_byGame.find(GameKey(platform, gameName));
    if (found == m_byGame.end())
        return result;
    result.reserve(found->second.size());
    for (const std::uint64_t id : found->second)
        if (const MediaRecord* record = GetRecord(id))
            result.push_back(record);
    return result;
}

std::vector<const MediaRecord*> MediaCacheStore::RecordsForGameAndType(std::int32_t platform, std::string_view gameName,
                                                                       std::int32_t mediaType) const
{
    std::vector<const MediaRecord*> result;
    for (const MediaRecord* record : RecordsForGame(platform, gameName))
        if (record->mediaType == mediaType)
            result.push_back(record);
    return result;
}

std::vector<const MediaRecord*> MediaCacheStore::RecordsForSystemAndType(std::int32_t platform, std::int32_t systemMediaType) const
{
    std::vector<const MediaRecord*> result;
    const auto found = m_bySystemPlatform.find(platform);
    if (found == m_bySystemPlatform.end())
        return result;
    for (const std::uint64_t id : found->second)
    {
        const MediaRecord* record = GetRecord(id);
        if (record != nullptr && record->isSystemMedia && record->systemMediaType == systemMediaType)
            result.push_back(record);
    }
    return result;
}

int MediaCacheStore::CountForSystemAndType(std::int32_t platform, std::int32_t systemMediaType) const
{
    return static_cast<int>(RecordsForSystemAndType(platform, systemMediaType).size());
}

int MediaCacheStore::CountForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType) const
{
    int count = 0;
    for (const MediaRecord* record : RecordsForGame(platform, gameName))
        if (record->mediaType == mediaType && !record->isPeekedOnly)
            ++count;
    return count;
}

const MediaRecord* MediaCacheStore::FindByUrlOrCrc(std::string_view url, std::string_view crc, std::int32_t platform, bool includePeekedOnly) const
{
    const std::pair<const std::unordered_map<std::string, std::vector<std::uint64_t>>*, std::string_view> lookups[2] = {{&m_byUrl, url},
                                                                                                                         {&m_byCrc, crc}};
    for (const auto& [index, key] : lookups)
    {
        if (key.empty())
            continue;
        const auto found = index->find(std::string(key));
        if (found == index->end())
            continue;
        for (const std::uint64_t id : found->second)
        {
            const MediaRecord* candidate = GetRecord(id);
            if (candidate == nullptr || candidate->platform != platform)
                continue;
            if (!includePeekedOnly && candidate->isPeekedOnly)
                continue;
            return candidate;
        }
    }
    return nullptr;
}

bool MediaCacheStore::SetPreferredForSlot(std::uint64_t id, std::int32_t slotType, bool preferred)
{
    MediaRecord* target = Mutable(id);
    if (target == nullptr || target->isSystemMedia)
        return false;
    if (preferred)
    {
        // The slot is pinned on one record of the game only, whatever the others' own media types are.
        const auto found = m_byGame.find(GameKey(target->platform, target->gameName.text));
        if (found != m_byGame.end())
            for (const std::uint64_t otherId : found->second)
                if (otherId != id)
                    if (MediaRecord* other = Mutable(otherId))
                        std::erase(other->preferredForTypes, slotType);
        if (!target->IsPreferredFor(slotType))
            target->preferredForTypes.push_back(slotType);
    }
    else
        std::erase(target->preferredForTypes, slotType);
    m_dirty = true;
    return true;
}

bool MediaCacheStore::SetSystemPreferredForSlot(std::uint64_t id, std::int32_t slotType, bool preferred)
{
    MediaRecord* target = Mutable(id);
    if (target == nullptr || !target->isSystemMedia)
        return false;
    if (preferred)
    {
        const auto found = m_bySystemPlatform.find(target->platform);
        if (found != m_bySystemPlatform.end())
            for (const std::uint64_t otherId : found->second)
                if (otherId != id)
                    if (MediaRecord* other = Mutable(otherId))
                        std::erase(other->preferredForSystemTypes, slotType);
        if (!target->IsPreferredForSystem(slotType))
            target->preferredForSystemTypes.push_back(slotType);
    }
    else
        std::erase(target->preferredForSystemTypes, slotType);
    m_dirty = true;
    return true;
}

bool MediaCacheStore::SetPreferred(std::uint64_t id, bool preferred)
{
    const MediaRecord* record = GetRecord(id);
    if (record == nullptr)
        return false;
    return record->isSystemMedia ? SetSystemPreferredForSlot(id, record->systemMediaType, preferred)
                                 : SetPreferredForSlot(id, record->mediaType, preferred);
}

bool MediaCacheStore::UpdateStorageLocation(std::uint64_t id, std::string_view newStorageLocation)
{
    MediaRecord* record = Mutable(id);
    if (record == nullptr)
        return false;
    record->storageLocation = CacheString(newStorageLocation);
    m_dirty = true;
    return true;
}

bool MediaCacheStore::RemoveRecord(std::uint64_t id)
{
    const auto found = m_records.find(id);
    if (found == m_records.end())
        return false;
    UnindexRecord(found->second);
    m_records.erase(found);
    m_dirty = true;
    return true;
}

} // namespace RetroManager
