#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Scraper/Cache/MediaRecord.h"
#include "Scraper/Cache/ScreenScraperGameEntry.h"

namespace RetroManagerTests
{

// Made-up scrape cache content, and writers that produce the files of the OLD versions (which the stores no longer write).
class TestScrapeCacheFiles
{
public:
    TestScrapeCacheFiles() = delete;

    // A game record with the given platform, name and type; every other field is filled with made-up values.
    static RetroManager::MediaRecord GameRecord(std::int32_t platform, const std::string& gameName, std::int32_t mediaType);
    static RetroManager::MediaRecord SystemRecord(std::int32_t platform, std::int32_t systemMediaType);
    // Records that use every kind of field: null and empty strings, a non-BMP character, unknown enum integers, preferred lists, peeked-only.
    static std::vector<RetroManager::MediaRecord> MixedRecords();

    // A media cache file of version 1, 2 or 3: only the fields that version had. The first bool of each record is the old "preferred" flag,
    // `preferred[i]` for record i (missing = false).
    static std::string OldMediaFile(std::uint32_t version, const std::vector<RetroManager::MediaRecord>& records, const std::vector<bool>& preferred);

    static RetroManager::ScreenScraperGameEntry ShardEntry(const std::string& gameName, bool found, int mediaCount);
};

} // namespace RetroManagerTests
