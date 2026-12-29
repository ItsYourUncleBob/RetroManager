#pragma once

#include <array>
#include <string>
#include <vector>

#include "Scraper/Metadata/MetadataField.h"
#include "Scraper/Metadata/MetadataSourceKind.h"
#include "Scraper/Scrape/ScrapeResult.h"

namespace RetroManager
{

// What a Scrape Metadata run did, for the Output panel: the numbers of the run and what the applier really changed.
struct MetadataReport
{
    static constexpr std::size_t MaxListedGames = 50;

    // --- the run ---
    std::size_t gamesInScope = 0;
    std::size_t gamesLookedAt = 0;
    // A source had text for the game / none had / every field the scrape may change is the user's / not looked at (cancelled).
    std::size_t gamesFound = 0;
    std::size_t gamesNotFound = 0;
    std::size_t gamesAllUser = 0;
    std::size_t gamesSkipped = 0;
    // ScreenScraper queries made, stored answers read, games ScreenScraper does not know, games whose ScreenScraper answer failed.
    std::size_t requests = 0;
    std::size_t storedAnswersRead = 0;
    std::size_t screenScraperNotFound = 0;
    std::size_t failedGames = 0;
    // The distinct safe failure texts and how many games each hit.
    std::vector<std::pair<std::string, std::size_t>> failures;
    // "system: game" of the games nothing was found for, the first MaxListedGames of them; and how many there are.
    std::vector<std::string> notFound;
    // --- the change ---
    // Games that got at least one field; games found whose values were all the same already; games that were gone when the result was applied.
    std::size_t gamesChanged = 0;
    std::size_t gamesUnchanged = 0;
    std::size_t gamesGone = 0;
    // Fields set, in total, per field and per source (indexed by MetadataSourceKind and MetadataFields::Index).
    std::size_t fieldsFilled = 0;
    std::array<std::size_t, MetadataFields::Count> perField{};
    std::array<std::size_t, 2> perSource{};
    std::array<std::array<std::size_t, MetadataFields::Count>, 2> perSourceAndField{};
    // Games whose name was changed (only with ScrapeGameNames on).
    std::size_t namesChanged = 0;
    // --- the run's end ---
    bool cancelled = false;
    bool stoppedEarly = false;
    std::string stopReason;
    ScrapeScreenScraperStatus screenScraper;
    std::vector<std::string> notes;
    double seconds = 0.0;
    // The project was changed (one undo step exists).
    bool changed = false;
};

} // namespace RetroManager
