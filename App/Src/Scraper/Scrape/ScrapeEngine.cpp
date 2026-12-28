#include "Scraper/Scrape/ScrapeEngine.h"

#include <chrono>
#include <thread>

#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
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

// One slot of the snapshot to run.
struct WorkItem
{
    const ScrapeSystemWork* system = nullptr;
    const ScrapeGameWork* game = nullptr;
    const ScrapeSlot* slot = nullptr;
};

// What every worker thread runs: takes the next slot until there are none left.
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
        if (item.game != nullptr)
        {
            if (work == Work::Reevaluate)
                processor.RunReevaluateSlot(*item.system, *item.game, *item.slot);
            else if (work == Work::Alternatives)
                processor.FetchGameAlternatives(*item.system, *item.game, *item.slot);
            else
                processor.RunGameSlot(*item.system, *item.game, *item.slot);
        }
        else if (work == Work::Alternatives)
            processor.FetchSystemAlternatives(*item.system, *item.slot);
        else
            processor.RunSystemSlot(*item.system, *item.slot);
        cache.SaveIfDue();
    }
}

} // namespace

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
    ScrapeSlotProcessor processor(services);

    for (const std::string& note : snapshot.notes)
        state.Note(note);

    // The slots, a game's together (its slots then share one ScreenScraper answer).
    std::vector<WorkItem> items;
    for (const ScrapeSystemWork& system : snapshot.systems)
    {
        for (const ScrapeSlot& slot : system.systemSlots)
            items.push_back({&system, nullptr, &slot});
        for (const ScrapeGameWork& game : system.games)
            for (const ScrapeSlot& slot : game.slots)
                items.push_back({&system, &game, &slot});
    }
    state.SetTotals(items.size(), snapshot.GameCount());

    const Work work = kind == Kind::Reevaluate ? Work::Reevaluate : (kind == Kind::Alternatives ? Work::Alternatives : Work::Scrape);
    std::atomic<std::size_t> next{0};
    const int threadCount = std::max(1, std::min<int>(m_options.workerThreads, static_cast<int>(items.size())));
    state.SetWorkerThreads(threadCount);
    std::vector<std::thread> threads;
    for (int i = 1; i < threadCount; ++i)
        threads.emplace_back(&WorkLoop, std::cref(items), std::ref(next), std::ref(processor), std::ref(cache), work);
    WorkLoop(items, next, processor, cache, work);
    for (std::thread& thread : threads)
        thread.join();

    state.EndLive();
    ScrapeRunResult run = state.Finish(cancel.load(), std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    if (auto saved = cache.SaveAll(); !saved)
        run.notes.push_back("The scrape cache could not be saved completely: " + std::string(saved.error().Message()));
    run.counts.filesWritten = cache.FilesWritten();
    return run;
}

} // namespace RetroManager
