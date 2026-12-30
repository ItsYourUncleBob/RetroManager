#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyScrapedMedia.h"

namespace RetroManager
{

// One `RetroScraperGame` of an old scraper project with its media records.
struct LegacyScrapedGame
{
    std::string romPath;
    // The name the old cache stored this game's records under.
    std::string gameName;
    std::string crc32;
    std::string md5;
    std::string screenScraperGameId;
    // True when the file had `ProcessedImageTags` with entries.
    bool hadProcessedTags = false;
    std::vector<LegacyScrapedMedia> media;
};

} // namespace RetroManager
