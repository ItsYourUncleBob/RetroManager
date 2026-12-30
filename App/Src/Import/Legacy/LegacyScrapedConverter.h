#pragma once

#include <vector>

#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyScrapedSystem.h"

namespace RetroManager
{

// The scraped systems, games and media of a `.scraperproj` into the project's `ScrapedData`. A scraper game is matched to the game of the same ROM path
// in the same system (see LegacyImport.md); one with no game is counted and left out. No instances.
class LegacyScrapedConverter
{
public:
    LegacyScrapedConverter() = delete;

    // Converts one old scraped system (call after the games exist). Matching is linear in the number of games.
    static void ConvertSystem(LegacyContext& context, const LegacyScrapedSystem& system);

    // The game of `state` for an old ROM path: exact (after RomKey), else the one game whose path differs only in case. Null when none; `byCase` tells
    // that the second rule was used.
    [[nodiscard]] static RetroGame* Match(LegacyContext::SystemState& state, const std::string& romPath, bool& byCase);
};

} // namespace RetroManager
