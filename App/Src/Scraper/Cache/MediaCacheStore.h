#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Error.h"
#include "Scraper/Cache/MediaRecord.h"

namespace RetroManager
{

// <cache root>/MediaCache.dat: every media file the scraper downloaded, shared by all projects that use the cache root, in the format the old
// RetroScraper writes (magic 'RMCX', version 4; versions 1 to 3 are read and upgraded in memory; Docs/Design/ScrapeCache.md). A port of the old
// MediaCacheStore with the same lookups.
//
// Records are kept in id order, which is file order: a file that is loaded and saved without a change is written byte for byte as it was
// read, new records come last (the old tool writes in the same order: its QMap is keyed by the id).
//
// Safety (plan 7.3): a missing file is an empty store. A file that is not a media cache (another magic), is newer than this program, or does
// not parse is an Error from Load, and from then on Save is refused with an Error and does not touch the file. Save writes a temporary file
// beside it and renames it over the file. Take a ScrapeCacheLock before changing a cache.
//
// Not thread safe. Pointers returned by the lookups stay valid until the record is removed or the store is loaded again.
class MediaCacheStore
{
public:
    static constexpr std::uint32_t Magic = 0x524D4358; // 'RMCX'
    static constexpr std::uint32_t CurrentVersion = 4;

    explicit MediaCacheStore(std::filesystem::path cacheRoot);

    // Reads <root>/MediaCache.dat. A missing file gives an empty store and success. The store is empty after an error.
    [[nodiscard]] std::expected<void, GenericData::Error> Load();
    // The same from the bytes of a file (for CacheDump and tests). `fileLabel` names the file in an error.
    [[nodiscard]] std::expected<void, GenericData::Error> LoadFromBytes(std::string_view bytes, std::string_view fileLabel = "MediaCache.dat");
    // The bytes Save writes: version 4, records in id order.
    [[nodiscard]] std::string Serialize() const;
    // Writes the file atomically and clears the dirty flag. An Error (and the file untouched) when the last Load failed.
    [[nodiscard]] std::expected<void, GenericData::Error> Save();
    // Save when the store is dirty, otherwise nothing.
    [[nodiscard]] std::expected<void, GenericData::Error> SaveIfDirty();

    const std::filesystem::path& CacheRoot() const { return m_cacheRoot; }
    std::filesystem::path FilePath() const;
    // The version of the file that was loaded (1 to 4); 0 when there was no file or the store was not loaded.
    std::uint32_t LoadedVersion() const { return m_loadedVersion; }
    // The error of the last Load when it failed, else null. While it is set Save is refused.
    const GenericData::Error* LoadError() const { return m_loadError ? &*m_loadError : nullptr; }
    bool IsDirty() const { return m_dirty; }
    void MarkDirty() { m_dirty = true; }

    // Assigns a new id (the record's own is ignored), appends it and indexes it. Returns the id.
    std::uint64_t AddRecord(const MediaRecord& record);
    // What the old tool does for a candidate it only looked at: nothing when a record with this URL or CRC is already known for the platform
    // (FindByUrlOrCrc, peeked or not); otherwise adds the record as peeked-only (no storage location, no size) and returns its id.
    std::optional<std::uint64_t> AddPeekedIfUnknown(const MediaRecord& record);

    std::size_t Size() const { return m_records.size(); }
    // Every record by id (= file order).
    const std::map<std::uint64_t, MediaRecord>& Records() const { return m_records; }
    const MediaRecord* GetRecord(std::uint64_t id) const;

    // The records of a game (platform and exact game name), in id order.
    std::vector<const MediaRecord*> RecordsForGame(std::int32_t platform, std::string_view gameName) const;
    std::vector<const MediaRecord*> RecordsForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType) const;
    // The system records of a platform with this system media type.
    std::vector<const MediaRecord*> RecordsForSystemAndType(std::int32_t platform, std::int32_t systemMediaType) const;
    int CountForSystemAndType(std::int32_t platform, std::int32_t systemMediaType) const;
    // Records of the game and type that have a file (peeked-only records do not count).
    int CountForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType) const;

    // The first record of the platform with this URL (when `url` is not empty), else the first with this CRC (when `crc` is not empty); a
    // record of another platform never matches. Peeked-only records are skipped unless includePeekedOnly. Null when none.
    const MediaRecord* FindByUrlOrCrc(std::string_view url, std::string_view crc, std::int32_t platform, bool includePeekedOnly = true) const;

    // Pins (or unpins) the record as the choice for the slot `slotType` and removes that slot from every other record of the same game. False
    // when the id is unknown or names a system record.
    bool SetPreferredForSlot(std::uint64_t id, std::int32_t slotType, bool preferred);
    // The same for a system record and the other system records of its platform. False when the id is unknown or not a system record.
    bool SetSystemPreferredForSlot(std::uint64_t id, std::int32_t slotType, bool preferred);
    // Pins or unpins the record for its own media type (system media type for a system record). False when the id is unknown.
    bool SetPreferred(std::uint64_t id, bool preferred);
    bool UpdateStorageLocation(std::uint64_t id, std::string_view newStorageLocation);
    // Removes the record. False when the id is unknown.
    bool RemoveRecord(std::uint64_t id);

private:
    static std::string GameKey(std::int32_t platform, std::string_view gameName);
    void Clear();
    void IndexRecord(const MediaRecord& record);
    void UnindexRecord(const MediaRecord& record);
    MediaRecord* Mutable(std::uint64_t id);

    std::filesystem::path m_cacheRoot;
    std::map<std::uint64_t, MediaRecord> m_records;
    std::unordered_map<std::string, std::vector<std::uint64_t>> m_byGame;
    std::unordered_map<std::string, std::vector<std::uint64_t>> m_byUrl;
    std::unordered_map<std::string, std::vector<std::uint64_t>> m_byCrc;
    std::unordered_map<std::int32_t, std::vector<std::uint64_t>> m_bySystemPlatform;
    std::uint64_t m_nextId = 1;
    std::uint32_t m_loadedVersion = 0;
    std::optional<GenericData::Error> m_loadError;
    bool m_dirty = false;
};

} // namespace RetroManager
