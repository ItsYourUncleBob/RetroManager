#pragma once

#include <cstdint>
#include <vector>

#include "Data/RetroEnums.h"
#include "Scraper/Cache/CacheString.h"

namespace RetroManager
{

// One record of MediaCache.dat: a media file the scraper downloaded (or only looked at: IsPeekedOnly), from either source. The fields are
// the old MediaCacheStore::MediaRecord. The enum fields are held as the raw integers of the file, so that a value this program does not know
// is kept and written back unchanged; the typed accessors cast.
struct MediaRecord
{
    // In-process only, never written: the order of the file (records are written in id order). 0 is invalid.
    std::uint64_t id = 0;

    // The old platform integer; CachePlatforms maps it to a system id.
    std::int32_t platform = 0;
    // Empty (and not null) for a system record.
    CacheString gameName;
    std::int32_t mediaType = 0;
    std::int32_t source = 0;
    // LaunchBox only (a URL without credentials); empty for ScreenScraper.
    CacheString sourceUrl;
    CacheString crc;
    CacheString md5;
    CacheString sha1;
    CacheString region;
    // Relative to <root>/<system>/, or an absolute path of a file used in place (ScrapeCachePaths).
    CacheString storageLocation;
    std::uint64_t fileSize = 0;
    std::int32_t imageWidth = 0;
    std::int32_t imageHeight = 0;
    // A record of the system's own media (logo, photo ...): systemMediaType names its slot and gameName is empty.
    bool isSystemMedia = false;
    std::int32_t systemMediaType = 0;
    // A candidate whose size is known but that was never downloaded: storageLocation is empty and fileSize 0, permanently.
    bool isPeekedOnly = false;
    // The slots (the primary media types of configured slots) this record is pinned as the chosen one for.
    std::vector<std::int32_t> preferredForTypes;
    std::vector<std::int32_t> preferredForSystemTypes;

    GameImageMediaType MediaType() const { return static_cast<GameImageMediaType>(mediaType); }
    SystemImageMediaType SystemMediaType() const { return static_cast<SystemImageMediaType>(systemMediaType); }
    RetroManager::MediaSource Source() const { return static_cast<RetroManager::MediaSource>(source); }
    void SetMediaType(GameImageMediaType value) { mediaType = static_cast<std::int32_t>(value); }
    void SetSystemMediaType(SystemImageMediaType value) { systemMediaType = static_cast<std::int32_t>(value); }
    void SetSource(RetroManager::MediaSource value) { source = static_cast<std::int32_t>(value); }

    bool IsPreferredFor(std::int32_t type) const;
    bool IsPreferredForSystem(std::int32_t type) const;
    // Pinned for any slot at all.
    bool IsPreferredAny() const { return isSystemMedia ? !preferredForSystemTypes.empty() : !preferredForTypes.empty(); }

    bool operator==(const MediaRecord& other) const = default;
};

} // namespace RetroManager
