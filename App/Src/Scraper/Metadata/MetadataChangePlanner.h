#pragma once

#include <vector>

#include "Scraper/Metadata/MetadataChange.h"
#include "Scraper/Metadata/MetadataGameState.h"
#include "Scraper/Metadata/MetadataMerger.h"

namespace RetroManager
{

// What the merged text of the sources changes in a game (pure). A field changes when: it is not the user's (origin User, never changed); the
// sources have a value for it (a field they have nothing for is left as it is, whatever it holds); the value is not empty; and it differs from
// the game's (a rating differs when it is more than 0.0005 away). The name only when `scrapeNames` is on. No instances.
class MetadataChangePlanner
{
public:
    MetadataChangePlanner() = delete;

    [[nodiscard]] static std::vector<MetadataFieldChange> Plan(const MetadataGameState& state, const MetadataMerged& merged, bool scrapeNames);
    // The fields a run asks the sources for in this game: every field that is not the user's (the name only when `scrapeNames`). Empty: nothing the
    // scrape could change.
    [[nodiscard]] static std::vector<MetadataField> WantedFields(const MetadataGameState& state, bool scrapeNames);
};

} // namespace RetroManager
