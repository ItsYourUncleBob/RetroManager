#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "Error.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

namespace RetroManager
{

// What the cache fill has done so far.
struct ScreenScraperCacheFillCounts
{
    // The games of the scope that are in the project and counted: the ones asked about, and the ones already in the shard.
    std::size_t gamesInScope = 0;
    // Left alone: already in the shard (and, with a refresh, not old enough).
    std::size_t alreadyKnown = 0;
    // To ask about in this run.
    std::size_t toFetch = 0;
    std::size_t done = 0;
    std::size_t found = 0;
    std::size_t notFound = 0;
    // Errors that stopped one game (retried, not cached): left for the next run.
    std::size_t failed = 0;
    // ScreenScraper queries made in this run, and what the account has left today (-1 when unknown).
    std::size_t requests = 0;
    long long dailyRemaining = -1;
};

// Where the cache fill reports to; the methods of ScrapeProgressSink are called as well (OnStarted with the number of games to ask about,
// OnNote, OnScreenScraperStatus). Called from worker threads: cheap and thread-safe.
class ScreenScraperCacheFillSink : public ScrapeProgressSink
{
public:
    // After every game.
    virtual void OnFillProgress(const ScreenScraperCacheFillCounts& counts) { (void)counts; }
};

struct ScreenScraperCacheFillOptions
{
    // Off (the default): only games without a shard entry are asked about. On: also those whose entry is older than `refreshDays`
    // (ScraperConfig::ScreenScraperCacheRefreshDays); the old entry is kept until the new answer replaces it.
    bool refreshOlder = false;
    int refreshDays = 0;
    // 0: as many as the throttle allows (the account's limit, read from its UserInfo).
    int workerThreads = 0;
    ScrapeEngineOptions engine;
};

struct ScreenScraperCacheFillInputs
{
    const ScreenScraperClient* screenScraper = nullptr;
    ScreenScraperThrottle* throttle = nullptr;
    int screenScraperMaxThreads = 0;
    int screenScraperRequestsPerMinute = 0;
    // Not loaded yet by the caller (shards load as they are used).
    ScreenScraperCacheStore* screenScraperCache = nullptr;
    std::filesystem::path cacheRoot;
};

struct ScreenScraperCacheFillResult
{
    ScreenScraperCacheFillCounts counts;
    // The ids the answers taught: for the applier (one undo step), like the scrape's.
    std::vector<ScrapeLearnedGameId> learnedIds;
    // The games in scope marked as not a game, asked about now or already known, by system and name.
    std::vector<ScrapeNotGame> notGames;
    bool cancelled = false;
    // Set when ScreenScraper became unusable (login, closed, quota, ...): the run stopped cleanly, what was learned is saved.
    bool stoppedEarly = false;
    std::string stopReason;
    // The limits of the account and what the run used: the peak of requests in flight, the requests made.
    ScrapeScreenScraperStatus screenScraper;
    std::vector<std::string> notes;
    double seconds = 0.0;

    // The learned ids as a run result, for ScrapeResultApplier::Apply (one undo step).
    [[nodiscard]] ScrapeRunResult ToRunResult() const;
};

// Asks ScreenScraper about every game in scope that is not in the shard yet (plan 7.7, D24), one GameInfo per game, on as many threads as the
// account allows, and keeps the answers in the shards (found: the media list; not found: remembered as such). No media is downloaded.
// Errors that may pass are retried and then left for the next run (never cached). A daily quota, a refused login or a closed API stops the
// run cleanly. The shards are saved now and then and at the end, so a run that is stopped (cancelled, quota, crash) is resumed by running
// it again: the games already in the shards are not asked about again.
class ScreenScraperCacheFill
{
public:
    ScreenScraperCacheFill(ScreenScraperCacheFillInputs inputs, ScreenScraperCacheFillOptions options = {});

    // `snapshot` comes from ScrapeSnapshotBuilder::Build(..., Purpose::CacheFill). Blocking; the errors are those before any work (no cache
    // folder, locked, ScreenScraper not set up).
    [[nodiscard]] std::expected<ScreenScraperCacheFillResult, GenericData::Error> Run(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                                      ScreenScraperCacheFillSink* sink);

private:
    ScreenScraperCacheFillInputs m_inputs;
    ScreenScraperCacheFillOptions m_options;
};

} // namespace RetroManager
