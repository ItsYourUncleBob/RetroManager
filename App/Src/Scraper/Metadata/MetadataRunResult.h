#pragma once

#include <string>
#include <vector>

#include "Scraper/Metadata/MetadataMerger.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "UniqueId.h"

namespace RetroManager
{

// How the run ended for one game.
enum class MetadataGameOutcome
{
    // A source gave some text (whether or not it changes the game).
    Found,
    // The sources asked had nothing for the game.
    NotFound,
    // Every field the scrape may change is the user's: no source was asked.
    AllUser,
    // Not looked at: the run was cancelled, or ScreenScraper was switched off before the game's turn.
    Skipped
};

// What the run found for one game (plain values, made on a worker thread, read by the applier on the main thread).
struct MetadataGameResult
{
    GenericData::UniqueId gameId;
    std::string systemId;
    std::string gameName;
    // The name the game's cache records are stored under, and whether the game's ScraperGame still has to be given it (see ScrapeGameWork). A rename
    // by the scrape fixes it first, so that the cache keeps finding the game's records.
    std::string cacheName;
    bool cacheNameIsNew = false;
    MetadataGameOutcome outcome = MetadataGameOutcome::Skipped;
    // The text of the sources, merged (empty for NotFound, AllUser and Skipped).
    MetadataMerged merged;
    // ScreenScraper was asked (a request was made) for this game.
    bool askedScreenScraper = false;
    // Not empty when ScreenScraper could not answer for this game (a safe text: no credential, no URL).
    std::string failure;
};

// Numbers of a run so far; plain.
struct MetadataRunCounts
{
    // The games of the run, and those finished.
    std::size_t games = 0;
    std::size_t done = 0;
    std::size_t found = 0;
    std::size_t notFound = 0;
    std::size_t allUser = 0;
    std::size_t skipped = 0;
    // Games whose ScreenScraper answer failed (counted once per game; the text is in the result).
    std::size_t failed = 0;
    // The fields the found text would change in the games as the snapshot saw them (the applier counts what it really changes).
    std::size_t fieldsPlanned = 0;
    // ScreenScraper game queries made in this run; answers read from the stored raw answers; ScreenScraper answers that were "not found".
    std::size_t requests = 0;
    std::size_t storedAnswersRead = 0;
    std::size_t screenScraperNotFound = 0;
    long long dailyRemaining = -1;
};

// Everything a finished run hands to the applier.
struct MetadataRunResult
{
    std::vector<MetadataGameResult> games;
    MetadataRunCounts counts;
    bool cancelled = false;
    // ScreenScraper became unusable during the run (login, closed, quota, ...): the games after that were read from stored answers and LaunchBox only.
    bool stoppedEarly = false;
    std::string stopReason;
    ScrapeScreenScraperStatus screenScraper;
    // Notes for the report (services that are off, the snapshot's notes, ...); never a credential or a URL with one.
    std::vector<std::string> notes;
    double seconds = 0.0;
    // The settings the run used (the applier plans against them).
    bool scrapeNames = false;
};

} // namespace RetroManager
