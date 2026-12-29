#include "Scraper/Metadata/MetadataRunner.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/Metadata/LaunchBoxTextSource.h"
#include "Scraper/Metadata/MetadataChangePlanner.h"
#include "Scraper/Metadata/MetadataSourceOrder.h"
#include "Scraper/Metadata/ScreenScraperTextParser.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/Scrape/ScreenScraperGameCatalog.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

struct Item
{
    const ScrapeSystemWork* system = nullptr;
    const ScrapeGameWork* game = nullptr;
};

// What the worker threads share.
struct Shared
{
    const MetadataSnapshot* snapshot = nullptr;
    std::vector<Item> items;
    std::vector<MetadataGameResult>* results = nullptr;
    std::atomic<std::size_t> next{0};
    ScrapeRunState* state = nullptr;
    ScreenScraperGameCatalog* catalog = nullptr;
    ScrapeCacheAccess* cache = nullptr;
    ScreenScraperThrottle* throttle = nullptr;
    const LaunchBoxTextSource* launchBox = nullptr;
    MetadataRunSink* sink = nullptr;
    std::filesystem::path cacheRoot;
    std::mutex mutex;
    MetadataRunCounts counts;
};

// The text of a stored answer: none when there is no stored answer for the id (`stored` says whether there was one), or it cannot be read (failure).
struct StoredText
{
    bool stored = false;
    std::optional<MetadataText> text;
    std::string failure;
};

StoredText ReadStored(const Shared& shared, const ScrapeSystemWork& system, const std::string& gameId)
{
    StoredText result;
    if (gameId.empty() || shared.cacheRoot.empty())
        return result;
    const auto loaded = ScreenScraperRawStore::Load(shared.cacheRoot, system.systemId, gameId);
    if (!loaded || !loaded->has_value())
        return result;
    result.stored = true;
    auto parsed = ScreenScraperTextParser::Parse(**loaded, shared.snapshot->preferences);
    if (parsed)
        result.text = std::move(*parsed);
    else
        result.failure = "the stored ScreenScraper answer cannot be read";
    return result;
}

// The ScreenScraper text of a game (see MetadataRunner). `asked` is set when a request was made for it, `failure` when no answer could be had.
std::optional<MetadataText> ScreenScraperText(Shared& shared, const ScrapeSystemWork& system, const ScrapeGameWork& game, bool& asked, std::string& failure)
{
    // 1. A game that has its ScreenScraper id: the answer stored under it.
    std::string gameId = game.screenScraperGameId;
    if (StoredText stored = ReadStored(shared, system, gameId); stored.stored)
    {
        {
            const std::scoped_lock lock(shared.mutex);
            ++shared.counts.storedAnswersRead;
        }
        failure = stored.failure;
        return stored.text;
    }
    // 2. What the shard remembers: not found (never asked again), or the id of the answer.
    bool shardFoundWithoutAnswer = false;
    if (shared.cache != nullptr)
    {
        if (const std::optional<ScreenScraperCacheGame> shard = shared.cache->FindShardEntry(system.systemId, game.cacheName))
        {
            if (!shard->found)
            {
                const std::scoped_lock lock(shared.mutex);
                ++shared.counts.screenScraperNotFound;
                return std::nullopt;
            }
            if (!shard->gameId.text.empty())
            {
                gameId = shard->gameId.text;
                if (StoredText stored = ReadStored(shared, system, gameId); stored.stored)
                {
                    const std::scoped_lock lock(shared.mutex);
                    ++shared.counts.storedAnswersRead;
                    failure = stored.failure;
                    return stored.text;
                }
                // The cache fill of an older version kept the media list and not the answer: ask once more, the answer is stored this time.
                shardFoundWithoutAnswer = true;
            }
        }
    }
    // 3. Ask (once; the catalog answers a second asker of the same game from the first).
    if (shared.catalog == nullptr)
        return std::nullopt;
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        const bool ignoreShard = shardFoundWithoutAnswer || attempt > 0;
        const ScreenScraperGameCatalog::Answer answer = shared.catalog->Get(system, game, ignoreShard);
        if (!answer)
        {
            if (answer.error().error != ScreenScraperError::Cancelled)
                failure = std::string("ScreenScraper: ") + std::string(ScreenScraperErrors::Describe(answer.error().error));
            return std::nullopt;
        }
        if (!(*answer)->found)
        {
            const std::scoped_lock lock(shared.mutex);
            ++shared.counts.screenScraperNotFound;
            return std::nullopt;
        }
        if (!(*answer)->fromShard)
            asked = true;
        if (StoredText stored = ReadStored(shared, system, (*answer)->gameId); stored.stored)
        {
            failure = stored.failure;
            return stored.text;
        }
        // Answered from a shard entry that appeared meanwhile and has no stored answer: ask once more, not from the shard.
        if (!(*answer)->fromShard)
        {
            failure = "the ScreenScraper answer could not be stored";
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<MetadataText> LaunchBoxText(const Shared& shared, const ScrapeSystemWork& system, const ScrapeGameWork& game)
{
    if (shared.launchBox == nullptr)
        return std::nullopt;
    LaunchBoxRequest request;
    request.platformNames = system.launchBoxNames;
    request.isArcade = system.isArcade;
    request.gameName = game.name;
    request.romBaseName = LaunchBoxNameKey::RomBaseName(game.romPath);
    return shared.launchBox->Find(request);
}

void Process(Shared& shared, std::size_t index)
{
    const Item& item = shared.items[index];
    MetadataGameResult& result = (*shared.results)[index];
    const MetadataSnapshot& snapshot = *shared.snapshot;
    const auto state = snapshot.states.find(item.game->gameId);
    if (state == snapshot.states.end())
        return;

    const std::vector<MetadataField> wanted = MetadataChangePlanner::WantedFields(state->second, snapshot.scrapeNames);
    bool failed = false;
    if (wanted.empty())
        result.outcome = MetadataGameOutcome::AllUser;
    else
    {
        const auto choice = snapshot.sourceOfSystem.find(item.system->systemId);
        const std::vector<MetadataSourceKind> order = MetadataSourceOrder::For(choice != snapshot.sourceOfSystem.end() ? choice->second : snapshot.projectSource);
        std::optional<MetadataText> screenScraper;
        std::optional<MetadataText> launchBox;
        for (std::size_t i = 0; i < order.size() && !shared.state->Cancelled(); ++i)
        {
            if (order[i] == MetadataSourceKind::ScreenScraper)
            {
                screenScraper = ScreenScraperText(shared, *item.system, *item.game, result.askedScreenScraper, result.failure);
                failed = failed || !result.failure.empty();
            }
            else
                launchBox = LaunchBoxText(shared, *item.system, *item.game);
            const std::optional<MetadataText>& first = order[i] == MetadataSourceKind::ScreenScraper ? screenScraper : launchBox;
            if (i == 0 && first.has_value() && !MetadataMerger::NeedsNext(*first, wanted))
                break;
        }
        if (shared.state->Cancelled())
            return;
        result.merged = MetadataMerger::Merge(order, screenScraper ? &*screenScraper : nullptr, launchBox ? &*launchBox : nullptr);
        const bool any = (screenScraper && !screenScraper->IsEmpty()) || (launchBox && !launchBox->IsEmpty());
        result.outcome = any ? MetadataGameOutcome::Found : MetadataGameOutcome::NotFound;
    }

    MetadataRunCounts counts;
    {
        const std::scoped_lock lock(shared.mutex);
        ++shared.counts.done;
        switch (result.outcome)
        {
        case MetadataGameOutcome::Found:
            ++shared.counts.found;
            shared.counts.fieldsPlanned += MetadataChangePlanner::Plan(state->second, result.merged, snapshot.scrapeNames).size();
            break;
        case MetadataGameOutcome::NotFound: ++shared.counts.notFound; break;
        case MetadataGameOutcome::AllUser: ++shared.counts.allUser; break;
        case MetadataGameOutcome::Skipped: break;
        }
        if (failed)
            ++shared.counts.failed;
        shared.counts.requests = shared.state->Counts().screenScraperGameInfoRequests;
        if (shared.throttle != nullptr)
            shared.counts.dailyRemaining = shared.throttle->DailyRemaining();
        counts = shared.counts;
    }
    if (shared.sink != nullptr)
        shared.sink->OnMetadataProgress(counts, item.game->name);
    if (shared.cache != nullptr)
        shared.cache->SaveIfDue();
}

void Work(Shared& shared)
{
    for (;;)
    {
        if (shared.state->Cancelled())
            return;
        const std::size_t index = shared.next.fetch_add(1);
        if (index >= shared.items.size())
            return;
        Process(shared, index);
    }
}

} // namespace

MetadataRunner::MetadataRunner(MetadataRunInputs inputs, MetadataRunOptions options) : m_inputs(std::move(inputs)), m_options(options)
{
}

std::expected<MetadataRunResult, Error> MetadataRunner::Run(const MetadataSnapshot& snapshot, const std::atomic<bool>& cancel, MetadataRunSink* sink)
{
    const auto started = std::chrono::steady_clock::now();
    const ScreenScraperCacheFillInputs& fill = m_inputs.screenScraper;
    const bool live = fill.screenScraper != nullptr && fill.throttle != nullptr && fill.screenScraperCache != nullptr;

    // Asking ScreenScraper changes the shards and the stored answers: only one program may do that.
    std::optional<ScrapeCacheLock> lock;
    if (live)
    {
        std::error_code ec;
        if (fill.cacheRoot.empty() || !std::filesystem::is_directory(fill.cacheRoot, ec))
            return std::unexpected(Error("The scrape cache folder does not exist", fill.cacheRoot));
        auto acquired = ScrapeCacheLock::Acquire(fill.cacheRoot);
        if (!acquired)
            return std::unexpected(acquired.error());
        lock.emplace(std::move(*acquired));
    }

    ScrapeRunState state(cancel, sink);
    MediaCacheStore unusedMediaCache(fill.cacheRoot);
    ScrapeCacheAccess::Settings settings;
    settings.saveEveryChanges = m_options.engine.saveEveryChanges;
    settings.saveEverySeconds = m_options.engine.saveEverySeconds;
    std::unique_ptr<ScrapeCacheAccess> cache;
    if (fill.screenScraperCache != nullptr)
        cache = std::make_unique<ScrapeCacheAccess>(fill.cacheRoot, unusedMediaCache, *fill.screenScraperCache, settings);
    std::unique_ptr<ScreenScraperGameCatalog> catalog;
    if (live)
    {
        catalog = std::make_unique<ScreenScraperGameCatalog>(*fill.screenScraper, *fill.throttle, *cache, state, m_options.engine);
        state.SetScreenScraperLimits(fill.screenScraperMaxThreads, fill.screenScraperRequestsPerMinute, fill.throttle->DailyRemaining());
        state.StartLive(*fill.throttle);
    }

    // LaunchBox's text, read from the index file for the length of the run.
    std::vector<std::string> notes = snapshot.scrape.notes;
    std::unique_ptr<LaunchBoxTextSource> launchBox;
    if (m_inputs.launchBox != nullptr)
    {
        std::string problem;
        std::shared_ptr<const LaunchBoxTextIndex> text = m_inputs.launchBox->Index().Text(&problem);
        if (text != nullptr)
            launchBox = std::make_unique<LaunchBoxTextSource>(*m_inputs.launchBox, std::move(text));
        else
            notes.push_back("LaunchBox text is not used: " + problem);
    }

    Shared shared;
    shared.snapshot = &snapshot;
    shared.state = &state;
    shared.catalog = catalog.get();
    shared.cache = cache.get();
    shared.throttle = live ? fill.throttle : nullptr;
    shared.launchBox = launchBox.get();
    shared.sink = sink;
    shared.cacheRoot = fill.cacheRoot;
    for (const ScrapeSystemWork& system : snapshot.scrape.systems)
        for (const ScrapeGameWork& game : system.games)
            shared.items.push_back({&system, &game});
    std::vector<MetadataGameResult> results(shared.items.size());
    for (std::size_t i = 0; i < results.size(); ++i)
    {
        results[i].gameId = shared.items[i].game->gameId;
        results[i].systemId = shared.items[i].system->systemId;
        results[i].gameName = shared.items[i].game->name;
        results[i].cacheName = shared.items[i].game->cacheName;
        results[i].cacheNameIsNew = shared.items[i].game->cacheNameIsNew;
    }
    shared.results = &results;
    shared.counts.games = shared.items.size();
    if (live)
        shared.counts.dailyRemaining = fill.throttle->DailyRemaining();
    state.SetTotals(0, shared.items.size());

    int threads = 1;
    if (live)
        threads = m_options.workerThreads > 0 ? m_options.workerThreads : fill.throttle->EffectiveThreads();
    threads = std::max(1, std::min<int>(threads, static_cast<int>(shared.items.size())));
    state.SetWorkerThreads(threads);
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i)
        pool.emplace_back(&Work, std::ref(shared));
    Work(shared);
    for (std::thread& thread : pool)
        thread.join();

    state.EndLive();
    MetadataRunResult result;
    result.games = std::move(results);
    result.counts = shared.counts;
    result.counts.requests = state.Counts().screenScraperGameInfoRequests;
    for (const MetadataGameResult& game : result.games)
        if (game.outcome == MetadataGameOutcome::Skipped)
            ++result.counts.skipped;
    result.cancelled = cancel.load();
    result.scrapeNames = snapshot.scrapeNames;
    if (live && !state.ScreenScraperEnabled())
    {
        result.stoppedEarly = true;
        result.stopReason = state.ScreenScraperOffReason();
    }
    ScrapeRunResult finished = state.Finish(result.cancelled, 0.0);
    result.screenScraper = finished.screenScraper;
    notes.insert(notes.end(), finished.notes.begin(), finished.notes.end());
    if (cache != nullptr && live)
        if (auto saved = cache->SaveAll(); !saved)
            notes.push_back("The ScreenScraper cache could not be saved completely: " + std::string(saved.error().Message()));
    result.notes = std::move(notes);
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return result;
}

} // namespace RetroManager
