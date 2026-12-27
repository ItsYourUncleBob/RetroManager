// An optional trial of the scraper media classes (what a slot shows, the alternatives, the index) on a real collection and a working copy of the
// scrape cache. It runs only when RETRO_REAL_PROJECT (a project folder, loaded in memory and NEVER saved) and RETRO_REAL_SCRAPE_CACHE (the WORKING
// COPY of the scrape cache) are set.
//
//   RETRO_REAL_MEDIA_SYSTEM   the system id (default snes)
//   RETRO_REAL_MEDIA_FETCH    1: also fetch alternatives for at most 3 games of the system with the real network, at most 60 HTTP requests
//                             (the developer credentials are in the build, the login comes from the Windows credential store); writes the cache copy
//
// Counts and times are printed; names, paths and credentials never are. Without the variables the test returns at once.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/RetroProject.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDHttpClient.h"
#include "GDLoader.h"
#include "GDWinHttpClient.h"
#include "GDWindowsLoginStore.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/MissingMediaIndex.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemClock.h"
#include "Systems/RetroSystemTable.h"

using namespace GenericData;
using namespace RetroManager;

namespace fs = std::filesystem;

namespace
{

std::string Env(const char* name)
{
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
}

double Since(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Counts requests and stops answering after a budget.
class BudgetHttp : public GDHttpClient
{
public:
    using Result = std::expected<GDHttpResponse, Error>;
    BudgetHttp(GDHttpClient& inner, std::size_t budget) : m_inner(inner), m_budget(budget) {}

    Result Send(const GDHttpRequest& request, const std::atomic<bool>* cancel = nullptr) override
    {
        {
            const std::scoped_lock lock(m_mutex);
            if (m_attempts >= m_budget)
                return std::unexpected(Error("the request budget of the trial is used up"));
            ++m_attempts;
        }
        return m_inner.Send(request, cancel);
    }
    Result Download(const GDHttpRequest&, const fs::path&, GDHttpProgress* = nullptr, const std::atomic<bool>* = nullptr) override
    {
        return std::unexpected(Error("the scrape never uses Download"));
    }
    std::size_t Attempts() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_attempts;
    }

private:
    GDHttpClient& m_inner;
    std::size_t m_budget;
    mutable std::mutex m_mutex;
    std::size_t m_attempts = 0;
};

} // namespace

TEST_CASE("Real project: resolve slots, collect alternatives and the missing-media index with no network (only with RETRO_REAL_PROJECT and RETRO_REAL_SCRAPE_CACHE)")
{
    const std::string folder = Env("RETRO_REAL_PROJECT");
    const std::string cacheText = Env("RETRO_REAL_SCRAPE_CACHE");
    if (folder.empty() || cacheText.empty())
        return;
    const fs::path cacheRoot = fs::path(cacheText);
    REQUIRE(fs::is_directory(cacheRoot));
    std::string systemId = Env("RETRO_REAL_MEDIA_SYSTEM");
    if (systemId.empty())
        systemId = "snes";

    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, fs::path(folder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    auto* project = dynamic_cast<RetroProject*>(document.Root());
    REQUIRE(project != nullptr);
    project->SetScrapeCacheRoot(cacheRoot.generic_string());

    std::vector<RetroGame*> games;
    RetroSystem* system = nullptr;
    for (const auto& child : project->Children())
        if (auto* data = dynamic_cast<GamesData*>(child.get()))
            for (const auto& inner : data->Children())
                if (auto* systems = dynamic_cast<RetroSystems*>(inner.get()))
                    for (const auto& systemChild : systems->Children())
                        if (auto* candidate = dynamic_cast<RetroSystem*>(systemChild.get()); candidate != nullptr && candidate->Name() == systemId)
                            system = candidate;
    REQUIRE(system != nullptr);
    for (const auto& child : system->Children())
        if (auto* game = dynamic_cast<RetroGame*>(child.get()); game != nullptr && game->IsEffectivelyIncluded())
            games.push_back(game);
    std::printf("RETRO_REAL_MEDIA: %zu included games in the system\n", games.size());

    MediaCacheStore cache(cacheRoot);
    REQUIRE(cache.Load().has_value());

    // (a) resolve every slot of every game, then the alternatives of every slot, then the index.
    MediaFileCheck files(true);
    ScrapedSlotResolver resolver(document, &files);
    std::size_t slots = 0;
    std::size_t resolvedSlots = 0;
    std::size_t orphans = 0;
    auto start = std::chrono::steady_clock::now();
    std::vector<ResolvedSlots> all;
    all.reserve(games.size());
    for (const RetroGame* game : games)
    {
        all.push_back(resolver.ResolveGame(*game, true));
        for (const ResolvedSlot& slot : all.back().slots)
        {
            ++slots;
            resolvedSlots += slot.resolved ? 1 : 0;
        }
        orphans += all.back().orphans.size();
    }
    std::printf("RETRO_REAL_MEDIA resolve: %zu slots, %zu resolved, %zu orphan nodes, %zu file checks, %.3f s\n", slots, resolvedSlots, orphans, files.Asked(), Since(start));

    start = std::chrono::steady_clock::now();
    std::size_t withAlternatives = 0;
    std::size_t entries = 0;
    for (const ResolvedSlots& resolved : all)
        for (const ResolvedSlot& slot : resolved.slots)
        {
            if (slot.isSystemSlot)
                continue;
            const std::vector<AlternativeEntry> list = AlternativesCollector::ForGameSlot(cache, *table, resolved, slot, &files);
            entries += list.size();
            withAlternatives += list.size() > 1 ? 1 : 0;
        }
    std::printf("RETRO_REAL_MEDIA alternatives: %zu entries, %zu slots with more than one, %.3f s\n", entries, withAlternatives, Since(start));

    start = std::chrono::steady_clock::now();
    AlternativeCounts counts(*table, &cache, nullptr, nullptr);
    std::size_t maybe = 0;
    for (std::size_t i = 0; i < games.size(); ++i)
        for (const ResolvedSlot& slot : all[i].slots)
            if (!slot.isSystemSlot)
                maybe += counts.ForGameSlot(*games[i], all[i], slot).any ? 1 : 0;
    std::printf("RETRO_REAL_MEDIA counts: %zu slots may have alternatives, %.3f s\n", maybe, Since(start));

    start = std::chrono::steady_clock::now();
    MissingMediaIndex index(document);
    std::size_t missingGames = 0;
    for (const RetroGame* game : games)
        missingGames += index.Game(*game).has_value() ? 1 : 0;
    const bool systemMissing = index.System(*system).has_value();
    std::printf("RETRO_REAL_MEDIA index: %zu games missing media, system %s, %.3f s\n", missingGames, systemMissing ? "missing" : "complete", Since(start));

    // (b) only with the extra switch: fetch alternatives for at most 3 games, at most 60 requests.
    if (Env("RETRO_REAL_MEDIA_FETCH") != "1")
        return;
    ScreenScraperSystemClock clock;
    std::atomic<bool> cancel{false};
    GDWinHttpClient real;
    GDWindowsLoginStore logins;
    BudgetHttp http(real, 60);
    auto services = ScrapeServices::Create(document, *table, http, &logins, clock, &cancel);
    REQUIRE_MESSAGE(services.has_value(), (services ? "" : services.error().ToString()));
    (*services)->ConnectScreenScraper(&cancel);
    std::size_t fetched = 0;
    std::size_t added = 0;
    for (std::size_t i = 0; i < games.size() && fetched < 3; ++i)
    {
        const ResolvedSlot* chosen = nullptr;
        for (const ResolvedSlot& slot : all[i].slots)
            if (!slot.isSystemSlot && !slot.isMix && !slot.gameTypes.empty())
            {
                chosen = &slot;
                break;
            }
        if (chosen == nullptr)
            continue;
        auto snapshot = AlternativesFetch::MakeSnapshot(document, *table, *games[i], chosen->slotId);
        if (!snapshot)
            continue;
        ScrapeEngine engine((*services)->EngineInputs());
        const auto run = engine.RunAlternatives(*snapshot, cancel, nullptr);
        REQUIRE_MESSAGE(run.has_value(), (run ? "" : run.error().ToString()));
        ++fetched;
        added += run->alternatives.size();
    }
    std::printf("RETRO_REAL_MEDIA fetch: %zu games, %zu records added, %zu requests\n", fetched, added, http.Attempts());
    CHECK(http.Attempts() <= 60);
}
