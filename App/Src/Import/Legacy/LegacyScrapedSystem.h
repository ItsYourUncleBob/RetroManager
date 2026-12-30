#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Import/Legacy/LegacyScrapedGame.h"

namespace RetroManager
{

// One `RetroScraperSystem`: the old platform (`platformNumber` is its number in the old enum, nothing when the file named a platform that is not
// one of the 40), its games and its system media.
struct LegacyScrapedSystem
{
    std::string platformText;
    std::optional<int> platformNumber;
    std::vector<LegacyScrapedGame> games;
    std::vector<LegacyScrapedMedia> systemMedia;
};

} // namespace RetroManager
