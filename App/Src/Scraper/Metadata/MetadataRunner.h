#pragma once

#include <atomic>
#include <expected>

#include "Error.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Metadata/MetadataRunResult.h"
#include "Scraper/Metadata/MetadataRunSink.h"
#include "Scraper/Metadata/MetadataSnapshot.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"

namespace RetroManager
{

// What a run uses; ScrapeServices::CacheFillInputs() and EngineInputs().launchBox give them.
struct MetadataRunInputs
{
    // The ScreenScraper client, throttle, shard store and cache folder. Without a client (ScreenScraper not set up) the run reads the answers that are
    // stored already and asks nothing.
    ScreenScraperCacheFillInputs screenScraper;
    // LaunchBox's index; null when LaunchBox is not used.
    const LaunchBoxResolver* launchBox = nullptr;
};

struct MetadataRunOptions
{
    // 0: as many as the throttle allows (one without ScreenScraper).
    int workerThreads = 0;
    // The ScreenScraper retry and save numbers (gameInfoAttempts, gameInfoBackoffMs, saveEveryChanges, saveEverySeconds); tests turn the waits down.
    ScrapeEngineOptions engine;
};

// Looks the text of every game of a snapshot up in the sources (the worker half of Scrape Metadata; nothing is read from or written to the model).
// For each game: when every field the scrape may change is the user's, nothing is asked. Else the sources of the game's system in their order (a
// second source is asked only when the first left one of the wanted fields empty):
//   * ScreenScraper: the raw answer stored for the game (ScreenScraperRawStore, found by the game's ScreenScraper id, else by the shard entry of its
//     cache name) is read; a "not found" the shard remembers is not asked again; a game without a stored answer is asked ONCE through the same catalog,
//     throttle and shard the cache fill uses (which stores the answer, so the next run reads it from disk). A ScreenScraper failure is reported for
//     the game and is never remembered.
//   * LaunchBox: the game found as the images are, its text read from the index (LaunchBoxTextSource).
// Then the two are merged (MetadataMerger). Blocking, with threads of its own; the cancel flag is polled between games and inside a ScreenScraper wait.
class MetadataRunner
{
public:
    MetadataRunner(MetadataRunInputs inputs, MetadataRunOptions options = {});

    // The errors are those before any work: the cache folder is missing or locked by another program. A cancelled run is a result with `cancelled`.
    [[nodiscard]] std::expected<MetadataRunResult, GenericData::Error> Run(const MetadataSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                           MetadataRunSink* sink);

private:
    MetadataRunInputs m_inputs;
    MetadataRunOptions m_options;
};

} // namespace RetroManager
