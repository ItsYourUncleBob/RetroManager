#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Error.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheGame.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"

namespace RetroManager
{

// The two cache stores as the worker threads of a run use them: every call takes one mutex, and what is read comes back as a copy (the stores
// are not thread-safe, and a pointer into them would not stay valid). The stores are saved here: now and then while the run goes on (after a
// number of changes or a number of seconds), and at the end, so a crash loses little and never leaves a half-written file (the stores write
// atomically).
class ScrapeCacheAccess
{
public:
    struct Settings
    {
        int saveEveryChanges = 200;
        int saveEverySeconds = 60;
    };

    ScrapeCacheAccess(std::filesystem::path cacheRoot, MediaCacheStore& media, ScreenScraperCacheStore& screenScraper, Settings settings);
    ScrapeCacheAccess(const ScrapeCacheAccess&) = delete;
    ScrapeCacheAccess& operator=(const ScrapeCacheAccess&) = delete;

    const std::filesystem::path& CacheRoot() const { return m_root; }
    // The file of a storage location of a system (the location is relative to the system's folder, or absolute).
    [[nodiscard]] std::filesystem::path FileOf(std::string_view systemId, std::string_view location) const;

    // --- reading ---

    // A record of this game and image type whose file is on disk, the one preferred for the type first, else the oldest. A record whose file
    // is gone is removed (self-heal; counted in `removedStale`); a record that names a missing absolute file is left and noted in `notes`.
    // `allowedBy`: only a record whose source that setting allows (SlotConfigMatch::Allows), or that is pinned for the type, is taken; empty: any.
    [[nodiscard]] std::optional<MediaRecord> FindSeed(std::int32_t platform, std::string_view gameName, std::int32_t mediaType, std::string_view systemId,
                                                      int& removedStale, std::vector<std::string>& notes, std::optional<ImageSource> allowedBy = std::nullopt);
    // The same for the system's own image of a type.
    [[nodiscard]] std::optional<MediaRecord> FindSystemSeed(std::int32_t platform, std::int32_t systemMediaType, std::string_view systemId, int& removedStale,
                                                            std::vector<std::string>& notes);
    // The record of an image that was downloaded already (same URL, or same CRC) on this platform, with its file on disk. Peeked-only records
    // do not count. A record whose file is gone is removed and the search goes on.
    [[nodiscard]] std::optional<MediaRecord> FindHit(std::string_view url, std::string_view crc, std::int32_t platform, std::string_view systemId,
                                                     int& removedStale, std::vector<std::string>& notes);
    // The game's OWN record of the same picture (same URL or CRC, same media type, file present): preferred to FindHit's answer, which may be the
    // record of another game and would make a copy again and again. Nothing is removed.
    [[nodiscard]] std::optional<MediaRecord> FindOwnHit(std::string_view url, std::string_view crc, std::int32_t platform, std::string_view gameName,
                                                        std::int32_t mediaType, std::string_view systemId);
    // The size of an image the cache knows (a real record or a peek), when it does.
    [[nodiscard]] std::optional<std::pair<int, int>> FindKnownSize(std::string_view url, std::string_view crc, std::int32_t platform);
    // True when a record of this game is pinned as the choice for the slot `slotType` (SetPreferredForSlot, or the old tool's flag).
    [[nodiscard]] bool IsPinned(std::int32_t platform, std::string_view gameName, std::int32_t slotType);
    [[nodiscard]] int CountForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType);
    [[nodiscard]] std::optional<ScreenScraperCacheGame> FindShardEntry(std::string_view systemId, std::string_view gameName);
    // The records of the game and image type (a copy, peeked-only ones included: the record says which they are), in id order.
    [[nodiscard]] std::vector<MediaRecord> RecordsForGameAndType(std::int32_t platform, std::string_view gameName, std::int32_t mediaType);
    // The CRCs of the game's medias ("jeu") of ScreenScraper's type string in the stored answer; nothing when there is no answer or it says the
    // game is not known.
    [[nodiscard]] std::vector<std::string> ShardMediaCrcs(std::string_view systemId, std::string_view gameName, std::string_view typeString);

    // --- writing ---

    // Reserves a free file name for a new file in <system>/<folder>/ (an empty placeholder file is created so that no other thread gets the
    // same name) and gives the storage location. Empty on a file error.
    [[nodiscard]] std::string ReserveLocation(std::string_view systemId, std::string_view folderName, std::string_view typeName, std::string_view extension);
    // Writes the bytes into the reserved file (atomically).
    [[nodiscard]] std::expected<void, GenericData::Error> WriteReserved(std::string_view systemId, std::string_view location, std::string_view bytes);
    // Deletes a reserved file that was not filled (or any file of the cache by its location).
    void Release(std::string_view systemId, std::string_view location);
    // A new record; the one with its id is returned. A peeked-only record of the same URL or CRC is removed first (it was only a peek).
    [[nodiscard]] MediaRecord AddRecord(MediaRecord record);
    // A peek: added when nobody knows the image yet. True when it was added.
    bool AddPeeked(MediaRecord record);
    void StoreShardEntry(std::string_view systemId, ScreenScraperCacheGame entry);

    // --- saving ---

    // Saves what is dirty: MediaCache.dat and the shards. The first error.
    [[nodiscard]] std::expected<void, GenericData::Error> SaveAll();
    // Saves when enough changed or enough time passed since the last save.
    void SaveIfDue();

    // Files created in the cache by this object (bytes written), records added.
    std::size_t FilesWritten() const;
    std::size_t RecordsAdded() const;

private:
    void Changed();
    void SaveLocked();
    std::optional<MediaRecord> SeedFrom(const std::vector<const MediaRecord*>& records, std::int32_t slotType, bool system, std::string_view systemId,
                                        int& removedStale, std::vector<std::string>& notes, std::optional<ImageSource> allowedBy = std::nullopt);

    std::filesystem::path m_root;
    MediaCacheStore& m_media;
    ScreenScraperCacheStore& m_screenScraper;
    Settings m_settings;
    mutable std::mutex m_mutex;
    int m_changesSinceSave = 0;
    std::chrono::steady_clock::time_point m_lastSave;
    std::size_t m_filesWritten = 0;
    std::size_t m_recordsAdded = 0;
    std::optional<GenericData::Error> m_saveError;
};

} // namespace RetroManager
