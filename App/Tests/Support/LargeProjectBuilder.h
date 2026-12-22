#pragma once

#include <cstddef>
#include <expected>
#include <memory>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Error.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerTests
{

// How big a generated project is.
struct LargeProjectSize
{
    int systems = 40;
    int gamesPerSystem = 1250;
    // Media records per scraped game; at most LargeProjectBuilder::MaxMediaPerGame.
    int mediaPerGame = 6;
    // How many games of each system (the first ones) get a ScraperGame with its media records; negative = all of them.
    int scrapedGamesPerSystem = -1;
};

// A generated project and the objects the callers look at.
struct LargeProject
{
    std::unique_ptr<GenericData::GDDocument> document;
    RetroManager::RetroGame* firstGame = nullptr;
    RetroManager::ScraperGame* firstScraperGame = nullptr;
    RetroManager::ScraperGameMedia* firstMedia = nullptr;
    std::size_t systemCount = 0;
    std::size_t gameCount = 0;
    std::size_t scraperGameCount = 0;
    std::size_t mediaCount = 0;
};

// Builds a project of many systems, games and scraped media in code, for the performance measurement (Perf/) and, at a small size,
// for a test that keeps the generator working. All names and texts are made up ("Game 01234"); the ids are deterministic, so the
// same size writes the same files. Not UI, not doctest: usable from the measurement program.
class LargeProjectBuilder
{
public:
    LargeProjectBuilder() = delete;

    static constexpr int MaxMediaPerGame = 12;

    // The systems are the first `size.systems` entries of `table`. Every RetroSystem gets `gamesPerSystem` RetroGames; the matching
    // ScraperSystem gets one ScraperGame per RetroGame, or only for the first `scrapedGamesPerSystem` of them (its Game reference set) with `mediaPerGame` ScraperGameMedia each (ConfigRef
    // set to one of the project's media slots). An impossible size is an Error. A failure while building (a programmer error) throws
    // std::logic_error.
    static std::expected<LargeProject, GenericData::Error> Build(const LargeProjectSize& size, const RetroManager::RetroSystemTable& table);
};

} // namespace RetroManagerTests
