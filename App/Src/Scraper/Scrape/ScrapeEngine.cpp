#include "Scraper/Scrape/ScrapeEngine.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <thread>

#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Scrape/ScrapeAlternativesPass.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeDownloader.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/Scrape/ScrapeSlotProcessor.h"
#include "Scraper/Scrape/ScreenScraperGameCatalog.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

// One unit of work: all the slots of one game (done by one worker, in order, so that they share the game's one ScreenScraper answer without
// waiting for another worker), or all the own slots of one system (`game` is null).
struct WorkItem
{
    const ScrapeSystemWork* system = nullptr;
    const ScrapeGameWork* game = nullptr;
    const std::vector<ScrapeSlot>* slots = nullptr;
};

// What a worker does with a slot.
enum class Work
{
    Scrape,
    Reevaluate,
    Alternatives
};

void WorkLoop(const std::vector<WorkItem>& items, std::atomic<std::size_t>& next, ScrapeSlotProcessor& processor, ScrapeCacheAccess& cache, Work work)
{
    for (;;)
    {
        const std::size_t index = next.fetch_add(1);
        if (index >= items.size())
            return;
        const WorkItem& item = items[index];
        for (const ScrapeSlot& slot : *item.slots)
        {
            // A cancelled run still goes through the slots: the processor ends each at once and reports it as skipped.
            if (item.game != nullptr)
            {
                if (work == Work::Reevaluate)
                    processor.RunReevaluateSlot(*item.system, *item.game, slot);
                else if (work == Work::Alternatives)
                    processor.FetchGameAlternatives(*item.system, *item.game, slot);
                else
                    processor.RunGameSlot(*item.system, *item.game, slot);
            }
            else if (work == Work::Alternatives)
                processor.FetchSystemAlternatives(*item.system, slot);
            else
                processor.RunSystemSlot(*item.system, slot);
            cache.SaveIfDue();
        }
    }
}

// Where each slot and game stands in the snapshot, so that the results come back in the order of the snapshot whatever the thread timing.
class SnapshotOrder
{
public:
    void AddGameSlot(const ScrapeGameWork& game, const ScrapeSlot& slot)
    {
        m_slots.emplace(GameKey(game.gameId, slot.slotId), m_slots.size());
        m_games.emplace(game.gameId.ToString(), m_games.size());
    }
    void AddSystemSlot(const ScrapeSystemWork& system, const ScrapeSlot& slot) { m_slots.emplace(SystemKey(system.systemId, slot.slotId), m_slots.size()); }

    void Sort(ScrapeRunResult& run) const
    {
        std::stable_sort(run.slots.begin(), run.slots.end(), [this](const ScrapeSlotResult& a, const ScrapeSlotResult& b) { return RankOf(a) < RankOf(b); });
        std::stable_sort(run.pixelcadeReview.begin(), run.pixelcadeReview.end(), [this](const PixelcadeReviewEntry& a, const PixelcadeReviewEntry& b) {
            return Rank(GameKey(a.gameId, a.slotId)) < Rank(GameKey(b.gameId, b.slotId));
        });
        std::stable_sort(run.learnedIds.begin(), run.learnedIds.end(), [this](const ScrapeLearnedGameId& a, const ScrapeLearnedGameId& b) {
            return GameRank(a.gameId) < GameRank(b.gameId);
        });
    }

private:
    static std::string GameKey(const GenericData::UniqueId& game, const GenericData::UniqueId& slot) { return game.ToString() + "\n" + slot.ToString(); }
    static std::string SystemKey(const std::string& system, const GenericData::UniqueId& slot) { return "S:" + system + "\n" + slot.ToString(); }
    std::size_t Rank(const std::string& key) const
    {
        const auto found = m_slots.find(key);
        return found == m_slots.end() ? m_slots.size() : found->second;
    }
    std::size_t RankOf(const ScrapeSlotResult& result) const
    {
        return Rank(result.isSystemSlot ? SystemKey(result.systemId, result.slotId) : GameKey(result.gameId, result.slotId));
    }
    std::size_t GameRank(const GenericData::UniqueId& game) const
    {
        const auto found = m_games.find(game.ToString());
        return found == m_games.end() ? m_games.size() : found->second;
    }

    std::map<std::string, std::size_t> m_slots;
    std::map<std::string, std::size_t> m_games;
};

} // namespace

int ScrapeEngine::WorkerCount(const ScrapeEngineOptions& options, const ScreenScraperThrottle* throttle, std::size_t units)
{
    int count = options.workerThreads;
    if (throttle != nullptr && !options.exactWorkerThreads)
        count = std::max(count, std::min(options.maxWorkerThreads, throttle->EffectiveThreads() + options.workerAllowance));
    return std::max(1, std::min<int>(count, static_cast<int>(std::min<std::size_t>(units, 1000000))));
}

ScrapeEngine::ScrapeEngine(ScrapeEngineInputs inputs, ScrapeEngineOptions options) : m_inputs(std::move(inputs)), m_options(options) {}

std::expected<ScrapeRunResult, Error> ScrapeEngine::Run(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel, ScrapeProgressSink* sink)
{
    return Execute(Kind::Scrape, snapshot, cancel, sink);
}

std::expected<ScrapeRunResult, Error> ScrapeEngine::RunReevaluate(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel, ScrapeProgressSink* sink)
{
    return Execute(Kind::Reevaluate, snapshot, cancel, sink);
}

std::expected<ScrapeRunResult, Error> ScrapeEngine::RunAlternatives(const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel, ScrapeProgressSink* sink)
{
    return Execute(Kind::Alternatives, snapshot, cancel, sink);
}

std::expected<ScrapeRunResult, Error> ScrapeEngine::Execute(Kind kind, const ScrapeSnapshot& snapshot, const std::atomic<bool>& cancel,
                                                            ScrapeProgressSink* sink)
{
    const auto started = std::chrono::steady_clock::now();
    if (m_inputs.http == nullptr || m_inputs.mediaCache == nullptr || m_inputs.screenScraperCache == nullptr)
        return std::unexpected(Error("The scrape engine is missing its HTTP client or its cache stores"));
    if (m_inputs.screenScraper != nullptr && m_inputs.throttle == nullptr)
        return std::unexpected(Error("The scrape engine has a ScreenScraper client but no throttle"));

    // Before any work: the cache folder, the lock, the media cache.
    std::error_code ec;
    if (m_inputs.cacheRoot.empty() || !std::filesystem::is_directory(m_inputs.cacheRoot, ec))
        return std::unexpected(Error("The scrape cache folder does not exist", m_inputs.cacheRoot));
    auto lock = ScrapeCacheLock::Acquire(m_inputs.cacheRoot);
    if (!lock)
        return std::unexpected(lock.error());
    if (auto loaded = m_inputs.mediaCache->Load(); !loaded)
        return std::unexpected(loaded.error());
    if (const Error* problem = m_inputs.mediaCache->LoadError())
        return std::unexpected(*problem);

    ScrapeRunState state(cancel, sink);
    ScrapeCacheAccess::Settings settings;
    settings.saveEveryChanges = m_options.saveEveryChanges;
    settings.saveEverySeconds = m_options.saveEverySeconds;
    ScrapeCacheAccess cache(m_inputs.cacheRoot, *m_inputs.mediaCache, *m_inputs.screenScraperCache, settings);
    ScrapeDownloader downloader(*m_inputs.http, m_inputs.screenScraper, m_inputs.throttle, state, m_options);

    std::unique_ptr<ScreenScraperGameCatalog> catalog;
    if (m_inputs.screenScraper != nullptr)
    {
        catalog = std::make_unique<ScreenScraperGameCatalog>(*m_inputs.screenScraper, *m_inputs.throttle, cache, state, m_options);
        state.SetScreenScraperLimits(m_inputs.screenScraperMaxThreads, m_inputs.screenScraperRequestsPerMinute, m_inputs.throttle->DailyRemaining());
        // The throttle may have served an earlier run: its counters start now, and the sink reads it live until EndLive.
        state.StartLive(*m_inputs.throttle);
    }
    else
        state.DisableScreenScraper("it is not set up");
    if (m_inputs.launchBox == nullptr)
        state.Note("LaunchBox is not used: its image index is not available");

    // The Pixelcade marquees folder is read once, and only when a slot of the run asks for it.
    PixelcadeIndex pixelcade;
    bool usesPixelcade = false;
    for (const ScrapeSystemWork& system : snapshot.systems)
    {
        for (const ScrapeSlot& slot : system.systemSlots)
            for (const ScrapeCandidate& candidate : slot.chain)
                usesPixelcade = usesPixelcade || (candidate.kind == ScrapeCandidate::Kind::GameMedia && candidate.source == ImageSource::PixelcadeOnly);
        for (const ScrapeGameWork& game : system.games)
            for (const ScrapeSlot& slot : game.slots)
                for (const ScrapeCandidate& candidate : slot.chain)
                    usesPixelcade = usesPixelcade || (candidate.kind == ScrapeCandidate::Kind::GameMedia && candidate.source == ImageSource::PixelcadeOnly);
    }
    if (usesPixelcade)
    {
        std::vector<std::string> ids;
        for (const ScrapeSystemWork& system : snapshot.systems)
            ids.push_back(system.pixelcadeId);
        pixelcade = PixelcadeIndex::Scan(snapshot.pixelcadeFolder, PixelcadeIndex::HyphenatedIds(ids));
        if (!pixelcade.Ready())
            state.Note("Pixelcade is not used: " + pixelcade.StateText() + " (Scraper configuration, Pixelcade marquees path)");
    }

    ScrapeSlotProcessor::Services services;
    services.cache = &cache;
    services.downloader = &downloader;
    services.catalog = catalog.get();
    services.screenScraper = m_inputs.screenScraper;
    services.launchBox = m_inputs.launchBox;
    services.pixelcade = usesPixelcade ? &pixelcade : nullptr;
    services.state = &state;
    services.options = m_options;
    services.maxFileBytes = snapshot.maxFileBytes;
    ScrapeSlotProcessor processor(services);

    for (const std::string& note : snapshot.notes)
        state.Note(note);

    // The units of work: a system's own slots together, then each game with all its slots (the game's one ScreenScraper answer is then asked
    // and used by one worker; other workers go on with other games).
    std::vector<WorkItem> items;
    SnapshotOrder order;
    std::size_t slotCount = 0;
    for (const ScrapeSystemWork& system : snapshot.systems)
    {
        if (!system.systemSlots.empty())
            items.push_back({&system, nullptr, &system.systemSlots});
        for (const ScrapeSlot& slot : system.systemSlots)
            order.AddSystemSlot(system, slot);
        slotCount += system.systemSlots.size();
        for (const ScrapeGameWork& game : system.games)
        {
            if (game.slots.empty())
                continue;
            items.push_back({&system, &game, &game.slots});
            for (const ScrapeSlot& slot : game.slots)
                order.AddGameSlot(game, slot);
            slotCount += game.slots.size();
        }
    }
    state.SetTotals(slotCount, snapshot.GameCount());

    const Work work = kind == Kind::Reevaluate ? Work::Reevaluate : (kind == Kind::Alternatives ? Work::Alternatives : Work::Scrape);
    std::atomic<std::size_t> next{0};
    const int threadCount = WorkerCount(m_options, catalog != nullptr ? m_inputs.throttle : nullptr, items.size());
    state.SetWorkerThreads(threadCount);
    std::vector<std::thread> threads;
    for (int i = 1; i < threadCount; ++i)
        threads.emplace_back(&WorkLoop, std::cref(items), std::ref(next), std::ref(processor), std::ref(cache), work);
    WorkLoop(items, next, processor, cache, work);
    for (std::thread& thread : threads)
        thread.join();

    state.EndLive();
    ScrapeRunResult run = state.Finish(cancel.load(), std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    order.Sort(run);
    // What the nodes the results become will say about alternatives, with the same rule as the icon, now that no slot is running any more.
    if (kind != Kind::Alternatives)
        ScrapeAlternativesPass::Run(snapshot, cache, m_inputs.launchBox, run);
    if (auto saved = cache.SaveAll(); !saved)
        run.notes.push_back("The scrape cache could not be saved completely: " + std::string(saved.error().Message()));
    run.counts.filesWritten = cache.FilesWritten();
    return run;
}

} // namespace RetroManager
