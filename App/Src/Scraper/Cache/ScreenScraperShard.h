#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Error.h"
#include "Scraper/Cache/ScreenScraperCacheGame.h"

namespace RetroManager
{

// One file of the ScreenScraper cache, <cache root>/ScreenScraperCache/<system>.dat: the answers about the games of one system (magic 'RSSC',
// version 4; Docs/Design/ScrapeCache.md). The old store hashed its entries by game name and wrote them in hash order; here the order of the
// file is kept, an entry that is replaced stays where it was and a new one goes last, so that a file that is loaded and saved without a change
// is written byte for byte as it was read.
//
// A missing file is an empty shard. A file with an older version (1 to 3) is discarded as the old tool discards it (this cache may be wiped
// and refetched at any time): the shard is empty and WasDiscarded() is true. A file with another magic, a newer version or data that does not
// parse is an Error, and Save is then refused. Not thread safe.
class ScreenScraperShard
{
public:
    static constexpr std::uint32_t Magic = 0x52535343; // 'RSSC'
    static constexpr std::uint32_t CurrentVersion = 4;

    // `file` is the path of the .dat file (ScrapeCachePaths::ScreenScraperFile).
    explicit ScreenScraperShard(std::filesystem::path file);

    [[nodiscard]] std::expected<void, GenericData::Error> Load();
    [[nodiscard]] std::expected<void, GenericData::Error> LoadFromBytes(std::string_view bytes, std::string_view fileLabel = "");
    [[nodiscard]] std::string Serialize() const;
    [[nodiscard]] std::expected<void, GenericData::Error> Save();

    const std::filesystem::path& FilePath() const { return m_file; }
    // The version of the file that was loaded; 0 when there was none.
    std::uint32_t LoadedVersion() const { return m_loadedVersion; }
    // True when the file had an older version and was dropped.
    bool WasDiscarded() const { return m_discarded; }
    const GenericData::Error* LoadError() const { return m_loadError ? &*m_loadError : nullptr; }
    bool IsDirty() const { return m_dirty; }

    std::size_t Size() const { return m_entries.size(); }
    // All entries in file order.
    const std::vector<ScreenScraperCacheGame>& Entries() const { return m_entries; }
    // The entry for this game name, or null. When a file holds a name twice the later entry is found (the old hash kept the last).
    const ScreenScraperCacheGame* Find(std::string_view gameName) const;
    // True when there is an entry fetched less than `refreshDays` calendar days before `now` (QDateTime::daysTo semantics).
    bool IsFresh(std::string_view gameName, int refreshDays, const QtDateTime& now) const;
    // Replaces the entry of the same game name or appends it.
    void ReplaceEntry(ScreenScraperCacheGame entry);

private:
    std::filesystem::path m_file;
    std::vector<ScreenScraperCacheGame> m_entries;
    std::unordered_map<std::string, std::size_t> m_byName;
    std::uint32_t m_loadedVersion = 0;
    std::optional<GenericData::Error> m_loadError;
    bool m_discarded = false;
    bool m_dirty = false;
};

} // namespace RetroManager
