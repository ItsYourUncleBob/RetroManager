#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One `RetroScraperGameMedia` or `RetroScraperSystemMedia` of an old scraper project. The enums are the new enums' values (the reader parsed the old
// names); `mediaTypeValid` is false when the file named a type that does not exist.
struct LegacyScrapedMedia
{
    bool isSystem = false;
    std::string name;
    std::string sourceUrl;
    std::string crc;
    std::string region;
    std::string storageLocation;
    std::uint64_t fileSize = 0;
    // `MediaSource`: 0 Unknown ... 3 Local.
    std::int32_t source = 0;
    // `GameImageMediaType` or `SystemImageMediaType`.
    std::int32_t mediaType = 0;
    bool mediaTypeValid = true;
    // The old UniqueId of the slot the record belongs to (game media only); 0 for none.
    std::uint64_t configRef = 0;
    bool locked = false;
    bool hasAlternatives = false;
};

} // namespace RetroManager
