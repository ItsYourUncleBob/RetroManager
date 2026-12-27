#pragma once

#include <cstdint>

#include "Scraper/Cache/CacheString.h"

namespace RetroManager
{

// One media item ScreenScraper lists for a game (the old SSMediaEntry). Never holds a URL: a media URL carries the account's credentials, so it
// is built at the moment of use from these parts.
struct ScreenScraperMediaEntry
{
    // ScreenScraper's own type string ("box-2D", "wheel", "ss" ...), not this program's enum.
    CacheString type;
    // "jeu" or "systeme".
    CacheString parent;
    CacheString region;
    // The disc or support number, needed to build the URL of multi-support media.
    CacheString support;
    CacheString crc;
    CacheString md5;
    CacheString sha1;
    CacheString format;
    std::uint64_t fileSize = 0;

    bool operator==(const ScreenScraperMediaEntry& other) const = default;
};

} // namespace RetroManager
