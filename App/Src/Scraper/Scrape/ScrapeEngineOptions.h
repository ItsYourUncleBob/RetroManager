#pragma once

#include <cstdint>

#include "Scraper/Scrape/RomSizeReader.h"

namespace RetroManager
{

// The numbers of a run that a test turns down (no sleeping) and a person may tune. The defaults are those of the old tool.
struct ScrapeEngineOptions
{
    // Blocking worker threads that walk the work units (a game with all its slots; the own slots of a system). This is the least number a run
    // starts. When ScreenScraper is in use the run starts more: the throttle's limit plus `workerAllowance` (so that workers busy with LaunchBox,
    // Pixelcade or cache copies leave no ScreenScraper permit idle), at most `maxWorkerThreads`, and never more than the work units. Without
    // ScreenScraper it starts `workerThreads`.
    int workerThreads = 4;
    int workerAllowance = 2;
    int maxWorkerThreads = 16;
    // True: start exactly `workerThreads` (at most the work units), whatever the account allows. For tests that need a fixed number.
    bool exactWorkerThreads = false;
    // ScreenScraper's game query: attempts and the wait before attempt n+1 (base times n); never cached when all fail.
    int gameInfoAttempts = 3;
    int gameInfoBackoffMs = 2000;
    // Reads the size of a game's ROM for that query; a test puts a counting function here.
    RomSizeReader::Function readRomSize = &RomSizeReader::Read;
    // A download is retried this many times at the same URL (a NOMEDIA answer is not retried), waiting backoff times the retry number.
    int downloadRetries = 2;
    int downloadBackoffMs = 500;
    // No bytes for this long ends a download.
    int inactivityTimeoutMs = 30000;
    // The most bytes of an image a dimension search reads to find its size.
    std::uint64_t peekBytes = 262144;
    // The candidates of one source a slot tries before it goes on to the next source, and the candidates a dimension search looks at.
    int maxCandidatesPerSource = 5;
    static constexpr int DefaultDimensionCandidates = 16;
    int maxDimensionCandidates = DefaultDimensionCandidates;
    // A fetch of alternatives looks at this many candidates of each media type of the slot's chain, per source (the same cap a dimension search has).
    int maxAlternativesPerTypeAndSource = DefaultDimensionCandidates;
    // The cache stores are saved after this many changes or seconds.
    int saveEveryChanges = 200;
    int saveEverySeconds = 60;
};

} // namespace RetroManager
