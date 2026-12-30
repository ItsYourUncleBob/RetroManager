#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"
#include "Scraper/Media/AlternativeSlotQuery.h"

namespace RetroManager
{

// One record of the media cache as the rule sees it.
struct AlternativeRecord
{
    std::string url;
    std::string crc;
    std::string location;
    // False for a record that was only peeked at, or that has no file location: it is no picture to offer.
    bool usable = false;
};

// A picture a source offers that is not in the cache.
struct AlternativeOffer
{
    std::string url;
    std::string crc;
};

// Where AlternativeSlotCheck reads what each source offers. One implementation reads the stores on the main thread (the icon of a cell), another reads
// what a scrape's worker may read (the stored value of a scrape). Nothing is written and nothing is downloaded.
class AlternativeSourceReader
{
public:
    virtual ~AlternativeSourceReader() = default;

    // The cache's records of the game and type (appended to `out`).
    virtual void CacheRecords(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeRecord>& out) = 0;
    // The CRCs of the media of the game ("jeu") of ScreenScraper's type string in ScreenScraper's STORED answer for the game; nothing when the
    // answer is missing or says the game is not known.
    virtual void ScreenScraperCrcs(const AlternativeSlotQuery& query, std::string_view typeString, std::vector<std::string>& out) = 0;
    // The images LaunchBox's index has for the game and type.
    virtual void LaunchBoxImages(const AlternativeSlotQuery& query, GameImageMediaType type, std::vector<AlternativeOffer>& out) = 0;
};

} // namespace RetroManager
