#pragma once

#include <string>
#include <unordered_map>

#include "Data/RetroEnums.h"
#include "Scraper/Metadata/MetadataGameState.h"
#include "Scraper/Metadata/MetadataPreferences.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"

namespace RetroManager
{

// Everything a Scrape Metadata run reads from the model, taken on the main thread before it starts: the games in scope (the same games and the same
// identity data as a scrape: ScrapeSnapshot of Purpose::CacheFill, so the two share the ScreenScraper answers), what each game holds now, and the
// settings. Plain values only.
struct MetadataSnapshot
{
    // The games, by system, as a cache fill sees them (no slots). Systems the table does not know have no games here (a note says so).
    ScrapeSnapshot scrape;
    // The current values and origins of each game of `scrape`.
    std::unordered_map<GenericData::UniqueId, MetadataGameState> states;
    // The source choice of each system (by system-table id): the first system configuration that covers it and chooses one, else the project's. Any is
    // kept as it is (it means ScreenScraper first).
    std::unordered_map<std::string, ImageSource> sourceOfSystem;
    ImageSource projectSource = ImageSource::Any;
    bool scrapeNames = false;
    MetadataPreferences preferences;

    [[nodiscard]] std::size_t GameCount() const { return scrape.GameCount(); }
};

} // namespace RetroManager
