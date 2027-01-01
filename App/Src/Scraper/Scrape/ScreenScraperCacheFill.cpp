#include "Scraper/Scrape/ScreenScraperCacheFill.h"

#include <chrono>
#include <mutex>
#include <thread>

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/QtDateTime.h"
#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/Scrape/ScreenScraperGameCatalog.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

struct FillItem
{
    const ScrapeSystemWork* system = nullptr;
    const ScrapeGameWork* game = nullptr;
};

// What the worker threads share.
struct FillShared
{
    const std::vector<FillItem>* items = nullptr;
    std::atomic<std::size_t> next{0};
    ScrapeRunState* state = nullptr;
    ScreenScraperGameCatalog* catalog = nullptr;
    ScrapeCacheAccess* cache = nullptr;
    ScreenScraperThrottle* throttle = nullptr;
    ScreenScraperCacheFillSink* sink = nullptr;
    bool refresh = false;
    std::mutex mutex;
    ScreenScraperCacheFillCounts counts;
    std::vector<ScrapeLearnedGameId> learned;
    std::string stopReason;
};

void Fill(FillShared& shared)
{
    for (;;)
    {
        if (shared.state->Cancelled() || !shared.state->ScreenScraperEnabled())
            return;
        const std::size_t index = shared.next.fetch_add(1);
        if (index >= shared.items->size())
            return;
        const FillItem& item = (*shared.items)[index];
        auto answer = shared.catalog->Get(*item.system, *item.game, shared.refresh);

        ScreenScraperCacheFillCounts counts;
        {
            const std::scoped_lock lock(shared.mutex);
            if (answer)
            {
                ++shared.counts.done;
                if ((*answer)->found)
                {
                    ++shared.counts.found;
                    if (item.game->screenScraperGameId.empty() && !(*answer)->gameId.empty())
                    {
                        ScrapeLearnedGameId learned;
                        learned.gameId = item.game->gameId;
                        learned.systemId = item.system->systemId;
                        learned.gameName = item.game->name;
                        learned.cacheName = item.game->cacheName;
                        learned.cacheNameIsNew = false;
                        learned.screenScraperGameId = (*answer)->gameId;
                        shared.learned.push_back(std::move(learned));
                    }
                }
                else
                    ++shared.counts.notFound;
            }
            else if (answer.error().error == ScreenScraperError::Cancelled || !shared.state->ScreenScraperEnabled())
            {
                // Not counted: the game was not answered (cancelled, or ScreenScraper was switched off by this very answer).
            }
            else
            {
                ++shared.counts.done;
                ++shared.counts.failed;
            }
            shared.counts.requests = shared.state->Counts().screenScraperGameInfoRequests;
            shared.counts.dailyRemaining = shared.throttle->DailyRemaining();
            counts = shared.counts;
        }
        if (shared.sink != nullptr)
            shared.sink->OnFillProgress(counts);
        shared.cache->SaveIfDue();
    }
}

} // namespace

ScrapeRunResult ScreenScraperCacheFillResult::ToRunResult() const
{
    ScrapeRunResult run;
    run.learnedIds = learnedIds;
    run.notGames = notGames;
    run.cancelled = cancelled;
    run.notes = notes;
    run.seconds = seconds;
    return run;
}

ScreenScraperCacheFill::ScreenScraperCacheFill(ScreenScraperCacheFillInputs inputs, ScreenScraperCacheFillOptions options)
    : m_inputs(std::move(inputs)), m_options(options)
{
}

std::expected<ScreenScraperCacheFillResult, Error> ScreenScraperCacheFill::Run(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                                              ScreenScraperCacheFillSink* sink)
{
    const auto started = std::chrono::steady_clock::now();
    if (m_inputs.screenScraper == nullptr || m_inputs.throttle == nullptr || m_inputs.screenScraperCache == nullptr)
        return std::unexpected(Error("ScreenScraper is not set up: the cache fill needs its client and its limits"));
    std::error_code ec;
    if (m_inputs.cacheRoot.empty() || !std::filesystem::is_directory(m_inputs.cacheRoot, ec))
        return std::unexpected(Error("The scrape cache folder does not exist", m_inputs.cacheRoot));
    auto lock = ScrapeCacheLock::Acquire(m_inputs.cacheRoot);
    if (!lock)
        return std::unexpected(lock.error());

    ScrapeRunState state(cancel, sink);
    // The media cache is not used; the access object wants one (it is never loaded or changed, so it is never written).
    MediaCacheStore unusedMediaCache(m_inputs.cacheRoot);
    ScrapeCacheAccess::Settings settings;
    settings.saveEveryChanges = m_options.engine.saveEveryChanges;
    settings.saveEverySeconds = m_options.engine.saveEverySeconds;
    ScrapeCacheAccess cache(m_inputs.cacheRoot, unusedMediaCache, *m_inputs.screenScraperCache, settings);
    ScreenScraperGameCatalog catalog(*m_inputs.screenScraper, *m_inputs.throttle, cache, state, m_options.engine);
    state.SetScreenScraperLimits(m_inputs.screenScraperMaxThreads, m_inputs.screenScraperRequestsPerMinute, m_inputs.throttle->DailyRemaining());
    // The throttle may have served an earlier run: its counters start now, and the sink reads it live until EndLive.
    state.StartLive(*m_inputs.throttle);

    // The games to ask about: no shard entry, or (refresh) an entry that is too old.
    FillShared shared;
    std::vector<FillItem> items;
    const QtDateTime now = QtDateTime::NowLocal();
    for (const ScrapeSystemWork& system : snapshot.systems)
    {
        for (const ScrapeGameWork& game : system.games)
        {
            ++shared.counts.gamesInScope;
            const std::optional<ScreenScraperCacheGame> entry = cache.FindShardEntry(system.systemId, game.cacheName);
            bool wanted = !entry.has_value();
            if (entry && m_options.refreshOlder)
                wanted = !entry->lastFetched.IsValid() || entry->lastFetched.DaysTo(now) > m_options.refreshDays;
            if (wanted)
                items.push_back({&system, &game});
            else
            {
                ++shared.counts.alreadyKnown;
                // A game that is not asked about again is still reported: its stored answer says whether it is a game.
                if (entry->found && !state.Cancelled() &&
                    ScreenScraperGameCatalog::StoredNotGame(m_inputs.cacheRoot, system.systemId, entry->gameId.text).value_or(false))
                    state.AddNotGame(system.systemId, game.gameId, game.name);
            }
        }
    }
    shared.counts.toFetch = items.size();
    shared.items = &items;
    shared.state = &state;
    shared.catalog = &catalog;
    shared.cache = &cache;
    shared.throttle = m_inputs.throttle;
    shared.sink = sink;
    shared.refresh = m_options.refreshOlder;
    shared.counts.dailyRemaining = m_inputs.throttle->DailyRemaining();
    state.SetTotals(items.size(), items.size());

    int threads = m_options.workerThreads > 0 ? m_options.workerThreads : m_inputs.throttle->EffectiveThreads();
    threads = std::max(1, std::min<int>(threads, static_cast<int>(items.size())));
    state.SetWorkerThreads(threads);
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i)
        pool.emplace_back(&Fill, std::ref(shared));
    Fill(shared);
    for (std::thread& thread : pool)
        thread.join();

    state.EndLive();
    ScreenScraperCacheFillResult result;
    result.counts = shared.counts;
    result.counts.requests = state.Counts().screenScraperGameInfoRequests;
    result.counts.dailyRemaining = m_inputs.throttle->DailyRemaining();
    result.learnedIds = std::move(shared.learned);
    result.cancelled = cancel.load();
    if (!state.ScreenScraperEnabled())
    {
        result.stoppedEarly = true;
        result.stopReason = state.ScreenScraperOffReason();
    }
    ScrapeRunResult finished = state.Finish(result.cancelled, 0.0);
    result.notes = finished.notes;
    result.notGames = std::move(finished.notGames);
    result.screenScraper = finished.screenScraper;
    if (auto saved = cache.SaveAll(); !saved)
        result.notes.push_back("The ScreenScraper cache could not be saved completely: " + std::string(saved.error().Message()));
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return result;
}

} // namespace RetroManager
