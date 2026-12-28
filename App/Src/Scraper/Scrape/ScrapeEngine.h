#pragma once

#include <atomic>
#include <expected>
#include <filesystem>

#include "Error.h"
#include "GDHttpClient.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

namespace RetroManager
{

// What a run works with (all owned by the caller, which keeps them alive until Run returns). Nothing here is the model.
struct ScrapeEngineInputs
{
    GenericData::GDHttpClient* http = nullptr;
    // Null: ScreenScraper is off. The throttle must then be given, and configured from the account's limits (ScrapeServices does).
    const ScreenScraperClient* screenScraper = nullptr;
    ScreenScraperThrottle* throttle = nullptr;
    // What the limits of the account are, for the progress report (the throttle holds the same numbers).
    int screenScraperMaxThreads = 0;
    int screenScraperRequestsPerMinute = 0;
    // Null: LaunchBox is off.
    const LaunchBoxResolver* launchBox = nullptr;
    // Not loaded yet: the run loads them after it has taken the lock on the cache.
    MediaCacheStore* mediaCache = nullptr;
    ScreenScraperCacheStore* screenScraperCache = nullptr;
    std::filesystem::path cacheRoot;
};

// The scrape (plan 7.3): works through the slots of a snapshot on a number of worker threads, fills the cache, and returns the results for
// the applier. It never touches the model. Blocking: call it from a pool task (or a test), not from the main thread.
//
// Before any work: the cache folder must exist and be writable, nobody else may hold the lock on it (ScrapeCacheLock, held until Run
// returns), and MediaCache.dat must load. Otherwise Run returns the error and has written nothing. Cancelling (the flag) is prompt: the
// requests under way are cancelled, no new slot is started, the stores are saved as they are and what was done so far is returned.
class ScrapeEngine
{
public:
    ScrapeEngine(ScrapeEngineInputs inputs, ScrapeEngineOptions options = {});

    // The number of worker threads of a run over `units` work units: the options' `workerThreads` at least; with ScreenScraper in use (a throttle)
    // and not `exactWorkerThreads`, the throttle's limit plus `workerAllowance` when that is more, at most `maxWorkerThreads`; never more than
    // the units, at least 1.
    [[nodiscard]] static int WorkerCount(const ScrapeEngineOptions& options, const ScreenScraperThrottle* throttle, std::size_t units);

    [[nodiscard]] std::expected<ScrapeRunResult, GenericData::Error> Run(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                        ScrapeProgressSink* sink);
    // Re-evaluate Best Matches: `snapshot` is made with ScrapeSnapshotBuilder::Purpose::Reevaluate. Same rules as Run (lock, cancel, saving);
    // the result goes to ScrapeResultApplier::Apply (the slots whose pick stays the best are `Unchanged`). Blocking: a worker thread.
    [[nodiscard]] std::expected<ScrapeRunResult, GenericData::Error> RunReevaluate(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                                  ScrapeProgressSink* sink);
    // Fetch alternatives: `snapshot` is made with Purpose::Alternatives. Every new record goes into the cache and to the sink's
    // OnAlternativeAdded as it arrives, and into ScrapeRunResult::alternatives; the model is never read. Blocking: a worker thread.
    [[nodiscard]] std::expected<ScrapeRunResult, GenericData::Error> RunAlternatives(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                                    ScrapeProgressSink* sink);

private:
    enum class Kind
    {
        Scrape,
        Reevaluate,
        Alternatives
    };
    [[nodiscard]] std::expected<ScrapeRunResult, GenericData::Error> Execute(Kind kind, const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                            ScrapeProgressSink* sink);

    ScrapeEngineInputs m_inputs;
    ScrapeEngineOptions m_options;
};

} // namespace RetroManager
