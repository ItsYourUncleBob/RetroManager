// An optional trial of the scrape engine on a real collection and a working copy of the scrape cache. It runs only when RETRO_REAL_PROJECT (a
// project folder) and RETRO_REAL_SCRAPE_CACHE (the WORKING COPY of the scrape cache, never the master) are set. The project is loaded in memory and
// never saved; only the cache folder is written, and only by the network run.
//
//   RETRO_REAL_SCRAPE_FILES=1      the videos-and-manuals trial (needs RETRO_REAL_SCRAPE_FILES_OUT, an empty scratch folder; it is a network run): ONE game, ONE Video and
//                                  ONE Manual slot (ScreenScraper only); the scratch folder is the cache of that run (the working copy of the cache is not
//                                  written); at most 12 requests, a 50 MB limit per file; prints the numbers of videos and manuals, their bytes, the files over the
//                                  limit and the notes (never names or paths). The files are streamed to disk, never held in memory.
//   RETRO_REAL_SCRAPE_SYSTEMS      comma separated system ids (default snes); the other systems are excluded in memory
//   RETRO_REAL_SCRAPE_MAX_GAMES    at most this many included games (default 25)
//   RETRO_REAL_SCRAPE_NETWORK      0 (default): the cache is read with a client that fails and counts; 1: one run with the real network (the
//                                  developer credentials are in the build, the login comes from the Windows credential store); at most
//                                  RETRO_REAL_SCRAPE_MAX_REQUESTS (default 150) HTTP requests
//
// Counts, sizes and times are printed; names, paths and credentials never are. Without the variables the test returns at once.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/RetroProject.h"
#include "Scraper/Scrape/ScrapeEngine.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDHttpClient.h"
#include "GDHttpResponse.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "GDWinHttpClient.h"
#include "GDWindowsLoginStore.h"
#include "Import/ImportRequest.h"
#include "Import/ImportService.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemClock.h"
#include "Scraper/Cache/MediaCacheStore.h"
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

// Counts requests by kind and bytes, and stops answering after a budget; with `network` false it never reaches the network.
class CountingHttp : public GDHttpClient
{
public:
    using Result = std::expected<GDHttpResponse, Error>;
    CountingHttp(GDHttpClient* inner, std::size_t budget) : m_inner(inner), m_budget(budget) {}

    Result Send(const GDHttpRequest& request, const std::atomic<bool>* cancel = nullptr) override
    {
        {
            const std::scoped_lock lock(m_mutex);
            ++m_attempts;
            ++m_byKind[Kind(request.url)];
            if (m_inner == nullptr || m_attempts > m_budget)
                return std::unexpected(Error(m_inner == nullptr ? "the network is off" : "the request budget of the trial is used up"));
            ++m_sent;
        }
        Result result = m_inner->Send(request, cancel);
        if (result)
        {
            const std::scoped_lock lock(m_mutex);
            m_bytes += result->body.size();
        }
        return result;
    }

    // Videos and manuals: counted like any request and passed on to the real client, which streams the file to disk; the file size is added to the bytes.
    Result Download(const GDHttpRequest& request, const fs::path& file, GDHttpProgress* progress = nullptr, const std::atomic<bool>* cancel = nullptr) override
    {
        {
            const std::scoped_lock lock(m_mutex);
            ++m_attempts;
            ++m_byKind[Kind(request.url)];
            if (m_inner == nullptr || m_attempts > m_budget)
                return std::unexpected(Error(m_inner == nullptr ? "the network is off" : "the request budget of the trial is used up"));
            ++m_sent;
        }
        Result result = m_inner->Download(request, file, progress, cancel);
        if (result)
        {
            std::error_code ec;
            const std::uintmax_t size = fs::file_size(file, ec);
            const std::scoped_lock lock(m_mutex);
            m_bytes += ec ? 0 : size;
        }
        return result;
    }

    std::size_t Attempts() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_attempts;
    }
    std::size_t Sent() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_sent;
    }
    std::uint64_t Bytes() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_bytes;
    }
    std::map<std::string, std::size_t> ByKind() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_byKind;
    }
    void Reset()
    {
        const std::scoped_lock lock(m_mutex);
        m_attempts = 0;
        m_sent = 0;
        m_bytes = 0;
        m_byKind.clear();
    }

private:
    static std::string Kind(const std::string& url)
    {
        if (url.find("ssuserInfos") != std::string::npos)
            return "ScreenScraper user info";
        if (url.find("jeuInfos") != std::string::npos)
            return "ScreenScraper game info";
        if (url.find("systemesListe") != std::string::npos)
            return "ScreenScraper system list";
        if (url.find("mediaJeu") != std::string::npos || url.find("mediaSysteme") != std::string::npos || url.find("mediaManuelJeu") != std::string::npos)
            return "ScreenScraper media";
        if (url.find("screenscraper") != std::string::npos)
            return "ScreenScraper other";
        return "LaunchBox or other";
    }

    GDHttpClient* m_inner;
    std::size_t m_budget;
    mutable std::mutex m_mutex;
    std::size_t m_attempts = 0;
    std::size_t m_sent = 0;
    std::uint64_t m_bytes = 0;
    std::map<std::string, std::size_t> m_byKind;
};

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    return nullptr;
}

template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

std::vector<std::string> Split(const std::string& text)
{
    std::vector<std::string> parts;
    std::stringstream stream(text);
    std::string part;
    while (std::getline(stream, part, ','))
        if (!part.empty())
            parts.push_back(part);
    return parts;
}

void PrintCounts(const char* label, const ScrapeRunResult& run, const CountingHttp& http)
{
    const ScrapeCounts& c = run.counts;
    std::printf("RETRO_REAL_SCRAPE %s: %zu slots; downloaded %zu, from cache %zu, seeded %zu, static %zu, system media %zu, not found %zu, failed %zu, skipped %zu\n",
                label, run.slots.size(), c.downloaded, c.fromCache, c.seeded, c.staticFile, c.systemMedia, c.notFound, c.failed, c.skipped);
    std::printf("  %.2f s; requests attempted %zu (sent %zu), body bytes %llu; GameInfo %zu, system lists %zu, SS downloads %zu, LB downloads %zu, peeks %zu\n",
                run.seconds, http.Attempts(), http.Sent(), static_cast<unsigned long long>(http.Bytes()), c.screenScraperGameInfoRequests,
                c.screenScraperSystemListRequests, c.screenScraperDownloads, c.launchBoxDownloads, c.peeks);
    std::printf("  new records %zu, files written %zu, stale records removed %zu, bytes downloaded %llu; ScreenScraper %s%s%s, daily remaining %lld\n", c.newRecords,
                c.filesWritten, c.staleRecordsRemoved, static_cast<unsigned long long>(c.bytesDownloaded), run.screenScraper.enabled ? "on" : "off",
                run.screenScraper.disabledReason.empty() ? "" : ": ", run.screenScraper.disabledReason.c_str(), run.screenScraper.dailyRemaining);
    for (const auto& [kind, count] : http.ByKind())
        std::printf("  requests, %-28s %zu\n", kind.c_str(), count);
    std::map<std::string, std::size_t> failures;
    for (const ScrapeSlotResult& slot : run.slots)
        if (slot.outcome == ScrapeOutcome::Failed || slot.outcome == ScrapeOutcome::NotFound)
            ++failures[std::string(ScrapeOutcomeName(slot.outcome)) + ": " + slot.failure.substr(0, 90)];
    for (const auto& [text, count] : failures)
        std::printf("  %-100s %zu\n", text.c_str(), count);
    std::printf("  videos %zu (%llu bytes), manuals %zu (%llu bytes), files over the limit %zu\n", c.videosDownloaded, static_cast<unsigned long long>(c.videoBytes),
                c.manualsDownloaded, static_cast<unsigned long long>(c.manualBytes), c.filesOverLimit);
    for (const std::string& note : run.notes)
        std::printf("  note: %s\n", note.substr(0, 160).c_str());
}

} // namespace

TEST_CASE("A real project scrapes against a working copy of the cache: the cache first with no network, then once with it (only with RETRO_REAL_PROJECT and RETRO_REAL_SCRAPE_CACHE)")
{
    const std::string folder = Env("RETRO_REAL_PROJECT");
    const std::string cacheText = Env("RETRO_REAL_SCRAPE_CACHE");
    if (folder.empty() || cacheText.empty())
        return;
    const bool filesTrial = Env("RETRO_REAL_SCRAPE_FILES") == "1" && !Env("RETRO_REAL_SCRAPE_FILES_OUT").empty();
    fs::path cacheRoot = fs::path(cacheText);
    if (filesTrial)
    {
        cacheRoot = fs::path(Env("RETRO_REAL_SCRAPE_FILES_OUT"));
        std::error_code createError;
        fs::create_directories(cacheRoot, createError);
    }
    REQUIRE(fs::is_directory(cacheRoot));
    const bool network = filesTrial || Env("RETRO_REAL_SCRAPE_NETWORK") == "1";
    std::size_t maxGames = 25;
    if (!Env("RETRO_REAL_SCRAPE_MAX_GAMES").empty())
        maxGames = static_cast<std::size_t>(std::atoi(Env("RETRO_REAL_SCRAPE_MAX_GAMES").c_str()));
    std::size_t maxRequests = 150;
    if (!Env("RETRO_REAL_SCRAPE_MAX_REQUESTS").empty())
        maxRequests = static_cast<std::size_t>(std::atoi(Env("RETRO_REAL_SCRAPE_MAX_REQUESTS").c_str()));
    if (filesTrial)
    {
        maxGames = 1;
        maxRequests = std::min<std::size_t>(maxRequests, 12);
    }
    std::vector<std::string> systemIds = Split(Env("RETRO_REAL_SCRAPE_SYSTEMS"));
    if (systemIds.empty())
        systemIds = {"snes"};

    const fs::path assets = RETRO_ASSETS_DIR;
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, fs::path(folder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    GDCommandStack stack;
    auto* project = dynamic_cast<RetroProject*>(document.Root());
    REQUIRE(project != nullptr);
    // In memory only: the cache the trial uses is the working copy.
    project->SetScrapeCacheRoot(cacheRoot.generic_string());

    GamesData* games = FindChild<GamesData>(*project);
    REQUIRE(games != nullptr);
    RetroSystems* systems = FindChild<RetroSystems>(*games);
    REQUIRE(systems != nullptr);

    // Games: the project's own; when the chosen systems have none, an import in memory (the sources are only read).
    const auto countGames = [&](const std::string& id) {
        std::size_t count = 0;
        for (const auto& child : systems->Children())
            if (const auto* system = dynamic_cast<const RetroSystem*>(child.get()); system != nullptr && system->Name() == id)
                for (const auto& game : system->Children())
                    if (dynamic_cast<const RetroGame*>(game.get()) != nullptr)
                        ++count;
        return count;
    };
    std::size_t have = 0;
    for (const std::string& id : systemIds)
        have += countGames(id);
    if (have == 0)
    {
        ImportRequest request;
        request.kind = ImportCommandKind::ImportData;
        const auto imported = ImportService::Run(document, stack, request, *table);
        REQUIRE_MESSAGE(imported.has_value(), (imported ? "" : imported.error().ToString()));
    }

    // Only the chosen systems and at most maxGames included games, in memory. The cache run prefers games the cache knows (so that it has
    // something to show); the network run prefers games it does not know (so that it has something to fetch). RETRO_REAL_SCRAPE_PICK=cached|uncached.
    MediaCacheStore knownCache(cacheRoot);
    REQUIRE(knownCache.Load().has_value());
    ScreenScraperCacheStore shardStore(cacheRoot);
    const ScrapeCacheNames cacheNames = ScrapeCacheNames::Build(*table, knownCache, shardStore);
    std::printf("RETRO_REAL_SCRAPE: the cache holds %zu names\n", cacheNames.NameCount());
    std::string pick = Env("RETRO_REAL_SCRAPE_PICK");
    if (pick.empty())
        pick = network ? "uncached" : "cached";
    struct Candidate
    {
        RetroGame* game;
        bool known;
    };
    std::vector<Candidate> candidates;
    std::map<std::string, std::size_t> mappedToCache;
    std::map<std::string, std::size_t> renamedByRule;
    std::size_t excluded = 0;
    for (const auto& child : systems->Children())
    {
        auto* system = dynamic_cast<RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        const bool chosen = systemIds[0] == "all" || std::find(systemIds.begin(), systemIds.end(), std::string(system->Name())) != systemIds.end();
        const RetroSystemInfo* info = table->Find(std::string(system->Name()));
        std::size_t systemIncluded = 0;
        std::size_t systemKnown = 0;
        for (const auto& gameChild : system->Children())
        {
            auto* game = dynamic_cast<RetroGame*>(gameChild.get());
            if (game == nullptr || !game->IsIncluded())
                continue;
            if (!chosen || info == nullptr)
            {
                game->SetIsIncluded(false);
                ++excluded;
                continue;
            }
            bool known = false;
            const std::string mapped = cacheNames.Choose(info->id, game->Name(), info->isArcade);
            for (const MediaRecord* record : knownCache.RecordsForGame(info->cacheId, mapped))
                if (!record->storageLocation.text.empty())
                    known = true;
            if (cacheNames.Has(info->id, mapped))
                ++mappedToCache[system->Name()];
            if (mapped != game->Name())
                ++renamedByRule[system->Name()];
            candidates.push_back({game, known});
            ++systemIncluded;
            if (known)
                ++systemKnown;
        }
        if (chosen && systemIncluded > 0)
            std::printf("  system %-14s %5zu included games: %5zu map to a name the cache holds (%zu of them by the tag rule), %5zu of those have image files\n",
                        std::string(system->Name()).c_str(), systemIncluded, mappedToCache[system->Name()], renamedByRule[system->Name()], systemKnown);
    }
    std::stable_sort(candidates.begin(), candidates.end(), [&](const Candidate& a, const Candidate& b) { return (pick == "cached") ? (a.known && !b.known) : (!a.known && b.known); });
    std::size_t included = 0;
    std::size_t knownInScope = 0;
    for (const Candidate& candidate : candidates)
    {
        if (included < maxGames)
        {
            ++included;
            if (candidate.known)
                ++knownInScope;
        }
        else
        {
            candidate.game->SetIsIncluded(false);
            ++excluded;
        }
    }
    std::printf("RETRO_REAL_SCRAPE: %zu of the games in scope are known to the cache\n", knownInScope);
    std::printf("RETRO_REAL_SCRAPE: %zu games in scope (%zu other included games left out), %s\n", included, excluded,
                network ? "network run" : "cache run, no network");
    REQUIRE(included > 0);

    // A typical configuration when the project has none: box front, screenshot, logo with a fallback to the box front.
    ScraperData* scraper = FindChild<ScraperData>(*project);
    REQUIRE(scraper != nullptr);
    ScraperConfig* config = FindChild<ScraperConfig>(*scraper);
    REQUIRE(config != nullptr);
    // RETRO_REAL_SCRAPE_TYPICAL=1 replaces the project's own configuration (in memory) with the typical one, for projects whose slots the cache
    // does not hold.
    if (Env("RETRO_REAL_SCRAPE_TYPICAL") == "1" || filesTrial)
    {
        std::vector<GDItem*> own;
        for (const auto& child : config->Children())
            if (dynamic_cast<ScraperSystemConfig*>(child.get()) != nullptr)
                own.push_back(child.get());
        for (GDItem* item : own)
            (void)config->RemoveChild(item);
        std::printf("RETRO_REAL_SCRAPE: the project's %zu system configurations are replaced by the typical one (in memory)\n", own.size());
    }
    if (filesTrial)
        config->SetMaxVideoOrManualMegabytes(50);
    if (FindChild<ScraperSystemConfig>(*config) == nullptr)
    {
        auto* systemConfig = Make<ScraperSystemConfig>(*config, "All Systems");
        auto* gameConfig = Make<ScraperGameConfig>(*systemConfig, "Games");
        for (const GameImageMediaType type : filesTrial ? std::vector<GameImageMediaType>{GameImageMediaType::Video, GameImageMediaType::Manual}
                                                          : std::vector<GameImageMediaType>{GameImageMediaType::BoxFront, GameImageMediaType::Screenshot})
        {
            auto* slot = Make<ScraperGameMediaConfig>(*gameConfig, type == GameImageMediaType::BoxFront ? "Box Front" : type == GameImageMediaType::Video ? "Video" : type == GameImageMediaType::Manual ? "Manual" : "Screenshot");
            slot->SetMediaType(type);
            slot->SetSource(filesTrial ? ImageSource::ScreenScraperOnly : ImageSource::LaunchBoxFirst);
        }
        if (filesTrial)
            std::printf("RETRO_REAL_SCRAPE: files trial: one Video and one Manual slot, limit 50 MB\n");
        if (!filesTrial)
        {
        auto* logo = Make<ScraperGameMediaConfig>(*gameConfig, "Logo");
        logo->SetMediaType(GameImageMediaType::ClearLogo);
        logo->SetSource(ImageSource::LaunchBoxFirst);
        auto* fallback = Make<ScraperGameMediaFallback>(*logo, "Box Front instead");
        fallback->SetMediaType(GameImageMediaType::BoxFront);
        fallback->SetSource(ImageSource::LaunchBoxFirst);
        }
        std::printf("RETRO_REAL_SCRAPE: the project has no scraper configuration; a typical one is built in memory\n");
    }

    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Project;
    auto built = ScrapeSnapshotBuilder::Build(document, request, *table, ScrapeSnapshotBuilder::Purpose::Scrape, &cacheNames);
    REQUIRE_MESSAGE(built.has_value(), (built ? "" : built.error().ToString()));
    if (!network)
    {
        // The cache run shows what the cache answers by itself: slots whose game has no cached image of the slot's first type, and system
        // images the cache lacks, are taken out (they would need the network, which is what the network run is for).
        std::size_t removed = 0;
        std::map<std::string, std::size_t> haveByType;
        std::map<std::string, std::size_t> missingByType;
        for (ScrapeSystemWork& system : built->systems)
        {
            const RetroSystemInfo* info = table->Find(system.systemId);
            for (ScrapeGameWork& game : system.games)
            {
                std::erase_if(game.slots, [&](const ScrapeSlot& slot) {
                    const bool has = info != nullptr && !slot.chain.empty() && slot.chain[0].kind == ScrapeCandidate::Kind::GameMedia &&
                                     knownCache.CountForGameAndType(info->cacheId, game.cacheName, static_cast<std::int32_t>(slot.chain[0].gameType)) > 0;
                    if (!slot.chain.empty())
                        ++(has ? haveByType : missingByType)[slot.slotName];
                    if (!has)
                        ++removed;
                    return !has;
                });
            }
            std::erase_if(system.games, [](const ScrapeGameWork& game) { return game.slots.empty(); });
            removed += system.systemSlots.size();
            system.systemSlots.clear();
        }
        for (const auto& [name, count] : haveByType)
            std::printf("  slot %-24s in the cache %5zu\n", name.c_str(), count);
        for (const auto& [name, count] : missingByType)
            std::printf("  slot %-24s missing      %5zu\n", name.c_str(), count);
        std::printf("RETRO_REAL_SCRAPE: cache run: %zu slots that would need the network are taken out\n", removed);
    }
    const auto snapshot = std::expected<ScrapeSnapshot, Error>(std::move(*built));
    std::printf("RETRO_REAL_SCRAPE: snapshot %zu games, %zu slots to do, %zu satisfied, %zu locked, %zu stale\n", snapshot->GameCount(), snapshot->SlotCount(),
                snapshot->slotsSatisfied, snapshot->slotsLocked, snapshot->slotsStale);

    {
        std::map<std::string, std::size_t> bySlot;
        for (const ScrapeSystemWork& system : snapshot->systems)
        {
            for (const ScrapeGameWork& game : system.games)
                for (const ScrapeSlot& slot : game.slots)
                    ++bySlot[slot.slotName + " (" + std::to_string(slot.chain.size()) + " levels, source " + std::to_string(static_cast<int>(slot.chain[0].source)) + ", type " +
                             std::to_string(static_cast<int>(slot.chain[0].gameType)) + ")"];
            for (const ScrapeSlot& slot : system.systemSlots)
                ++bySlot["system: " + slot.slotName];
        }
        for (const auto& [name, count] : bySlot)
            std::printf("  slot %-60s %zu\n", name.c_str(), count);
    }

    ScreenScraperSystemClock clock;
    std::atomic<bool> cancel{false};
    std::size_t recordsBefore = knownCache.Records().size();
    std::size_t peekedBefore = 0;
    for (const auto& [id, record] : knownCache.Records())
        if (record.storageLocation.text.empty() && !record.isSystemMedia)
            ++peekedBefore;
    ScrapeRunResult first;
    bool ran = false;
    {
        GDWinHttpClient real;
        GDWindowsLoginStore logins;
        CountingHttp http(network ? static_cast<GDHttpClient*>(&real) : nullptr, network ? maxRequests : 0);
        auto services = ScrapeServices::Create(document, *table, http, network ? &logins : nullptr, clock, &cancel);
        REQUIRE_MESSAGE(services.has_value(), (services ? "" : services.error().ToString()));
        (*services)->ConnectScreenScraper(&cancel);
        for (const std::string& note : (*services)->Notes())
            std::printf("RETRO_REAL_SCRAPE services note: %s\n", note.substr(0, 160).c_str());
        std::printf("RETRO_REAL_SCRAPE: LaunchBox %s, ScreenScraper %s\n", (*services)->LaunchBoxOn() ? "on" : "off", (*services)->ScreenScraperOn() ? "on" : "off");
        http.Reset();
        ScrapeEngine engine((*services)->EngineInputs());
        const auto run = engine.Run(*snapshot, cancel, nullptr);
        REQUIRE_MESSAGE(run.has_value(), (run ? "" : run.error().ToString()));
        first = *run;
        ran = true;
        PrintCounts(network ? "network run" : "cache run", first, http);
        if (!network)
            CHECK(http.Attempts() == 0);
        CHECK_FALSE(first.cancelled);
    }
    REQUIRE(ran);

    // New records, real and peeked-only, and the ranking of the first dimension searches (sizes only).
    if (network)
    {
        MediaCacheStore after(cacheRoot);
        REQUIRE(after.Load().has_value());
        std::size_t peekedAfter = 0;
        for (const auto& [id, record] : after.Records())
            if (record.storageLocation.text.empty() && !record.isSystemMedia)
                ++peekedAfter;
        std::printf("RETRO_REAL_SCRAPE records: %zu -> %zu; peeked-only %zu -> %zu; real %zu -> %zu\n", recordsBefore, after.Records().size(), peekedBefore, peekedAfter,
                    recordsBefore - peekedBefore - 171, after.Records().size() - peekedAfter - 171);
        std::map<UniqueId, const ScrapeSlot*> slotsById;
        for (const ScrapeSystemWork& system : snapshot->systems)
            for (const ScrapeGameWork& game : system.games)
                for (const ScrapeSlot& slot : game.slots)
                    slotsById[slot.slotId] = &slot;
        int shown = 0;
        for (const ScrapeSlotResult& result : first.slots)
        {
            const auto found = slotsById.find(result.slotId);
            if (found == slotsById.end() || !result.hasRecord || !found->second->chain[0].HasDimensionSearch() || result.isSystemSlot || shown >= 3)
                continue;
            const ScrapeCandidate& wish = found->second->chain[0];
            std::printf("  ranking %d: wish %dx%d (tolerance %.2f, mode %d); winner %dx%d level %d, source %d; candidates known for the game and type:", shown + 1, wish.preferredWidth,
                        wish.preferredHeight, wish.dimensionTolerance, static_cast<int>(wish.dimensionMatch), result.record.imageWidth, result.record.imageHeight, result.level,
                        result.record.source);
            for (const MediaRecord* record : after.RecordsForGameAndType(result.record.platform, result.cacheName, result.record.mediaType))
                std::printf(" %dx%d%s", record->imageWidth, record->imageHeight, record->storageLocation.text.empty() ? "(peeked)" : "");
            std::printf("\n");
            ++shown;
        }
    }

    // Apply in memory, as one undo step, then undo it again.
    {
        MediaCacheStore cache(cacheRoot);
        REQUIRE(cache.Load().has_value());
        const std::size_t before = stack.Count();
        const auto applied = ScrapeResultApplier::Apply(document, stack, first, cache);
        REQUIRE_MESSAGE(applied.has_value(), (applied ? "" : applied.error().ToString()));
        std::printf("RETRO_REAL_SCRAPE apply: systems %zu, games %zu, game media %zu, system media %zu, stale removed %zu, cache names %zu, ids learned %zu, alternatives %zu; undo steps made %zu\n",
                    applied->systemsCreated, applied->gamesCreated, applied->gameMediaCreated, applied->systemMediaCreated, applied->staleRemoved,
                    applied->cacheNamesFixed, applied->gameIdsLearned, applied->hasAlternativesChanged, stack.Count() - before);
        CHECK(stack.Count() - before <= 1);
    }

    // The same scope again: nothing is left to do and nothing is asked. (Only with the network run: the cache run's slots that are not in the
    // cache stay open by design.)
    if (network)
    {
        const auto again = ScrapeSnapshotBuilder::Build(document, request, *table, ScrapeSnapshotBuilder::Purpose::Scrape, &cacheNames);
        REQUIRE(again.has_value());
        GDWinHttpClient real;
        GDWindowsLoginStore logins;
        CountingHttp http(&real, maxRequests);
        auto services = ScrapeServices::Create(document, *table, http, &logins, clock, &cancel);
        REQUIRE(services.has_value());
        (*services)->ConnectScreenScraper(&cancel);
        http.Reset();
        ScrapeEngine engine((*services)->EngineInputs());
        const auto run = engine.Run(*again, cancel, nullptr);
        REQUIRE(run.has_value());
        std::printf("RETRO_REAL_SCRAPE second run: %zu slots left to do\n", again->SlotCount());
        PrintCounts("second run", *run, http);
        CHECK(http.Attempts() == 0);
    }

    // The report text for the first run (no names).
    const std::string text = ScrapeReport::Text(first, "Trial", "now");
    std::printf("RETRO_REAL_SCRAPE report: %zu bytes of text\n", text.size());
}

namespace
{

class CancelAfterSink : public ScreenScraperCacheFillSink
{
public:
    CancelAfterSink(std::atomic<bool>* cancel, std::size_t after) : m_cancel(cancel), m_after(after) {}
    void OnFillProgress(const ScreenScraperCacheFillCounts& counts) override
    {
        if (m_cancel != nullptr && counts.done >= m_after)
            m_cancel->store(true);
    }

private:
    std::atomic<bool>* m_cancel;
    std::size_t m_after;
};

void PrintFill(const char* label, const ScreenScraperCacheFillResult& result, const CountingHttp& http)
{
    const ScreenScraperCacheFillCounts& c = result.counts;
    std::printf("RETRO_REAL_FILL %s: in scope %zu, already known %zu, to fetch %zu, done %zu: found %zu, not found %zu, failed %zu; requests (counted by the run) %zu, attempted by the client %zu; "
                "daily remaining %lld; %.2f s; cancelled %d, stopped early %d %s\n",
                label, c.gamesInScope, c.alreadyKnown, c.toFetch, c.done, c.found, c.notFound, c.failed, c.requests, http.Attempts(), c.dailyRemaining, result.seconds,
                result.cancelled ? 1 : 0, result.stoppedEarly ? 1 : 0, result.stopReason.substr(0, 80).c_str());
    for (const std::string& note : result.notes)
        std::printf("  note: %s\n", note.substr(0, 160).c_str());
}

} // namespace

TEST_CASE("A real cache fill asks ScreenScraper about a few games, resumes after a cancel and then asks nothing (only with RETRO_REAL_PROJECT, RETRO_REAL_SCRAPE_CACHE and RETRO_REAL_FILL=1)")
{
    const std::string folder = Env("RETRO_REAL_PROJECT");
    const std::string cacheText = Env("RETRO_REAL_SCRAPE_CACHE");
    if (folder.empty() || cacheText.empty() || Env("RETRO_REAL_FILL") != "1")
        return;
    const fs::path cacheRoot = fs::path(cacheText);
    REQUIRE(fs::is_directory(cacheRoot));
    std::size_t maxGames = 15;
    if (!Env("RETRO_REAL_FILL_MAX_GAMES").empty())
        maxGames = static_cast<std::size_t>(std::atoi(Env("RETRO_REAL_FILL_MAX_GAMES").c_str()));
    std::size_t maxRequests = 20;
    if (!Env("RETRO_REAL_FILL_MAX_REQUESTS").empty())
        maxRequests = static_cast<std::size_t>(std::atoi(Env("RETRO_REAL_FILL_MAX_REQUESTS").c_str()));
    std::size_t cancelAfter = 5;
    std::vector<std::string> systemIds = Split(Env("RETRO_REAL_SCRAPE_SYSTEMS"));
    if (systemIds.empty())
        systemIds = {"snes", "nes"};

    const fs::path assets = RETRO_ASSETS_DIR;
    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(document, fs::path(folder)).has_value());
    auto* project = dynamic_cast<RetroProject*>(document.Root());
    REQUIRE(project != nullptr);
    project->SetScrapeCacheRoot(cacheRoot.generic_string());
    GamesData* games = FindChild<GamesData>(*project);
    REQUIRE(games != nullptr);
    RetroSystems* systems = FindChild<RetroSystems>(*games);
    REQUIRE(systems != nullptr);

    // The first games, of the chosen systems, that have no shard entry under the name the cache would give them.
    MediaCacheStore media(cacheRoot);
    REQUIRE(media.Load().has_value());
    ScreenScraperCacheStore shards(cacheRoot);
    const ScrapeCacheNames names = ScrapeCacheNames::Build(*table, media, shards);
    std::size_t picked = 0;
    std::size_t withoutEntry = 0;
    std::size_t withEntry = 0;
    for (const auto& child : systems->Children())
    {
        auto* system = dynamic_cast<RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        const bool chosen = std::find(systemIds.begin(), systemIds.end(), std::string(system->Name())) != systemIds.end();
        const RetroSystemInfo* info = table->Find(std::string(system->Name()));
        for (const auto& gameChild : system->Children())
        {
            auto* game = dynamic_cast<RetroGame*>(gameChild.get());
            if (game == nullptr || !game->IsIncluded())
                continue;
            bool wanted = false;
            if (chosen && info != nullptr)
            {
                const auto shard = shards.Shard(info->id);
                const std::string cacheName = names.Choose(info->id, game->Name(), info->isArcade);
                const bool has = shard && (*shard)->Find(cacheName) != nullptr;
                (has ? withEntry : withoutEntry) += 1;
                if (!has && picked < maxGames)
                {
                    wanted = true;
                    ++picked;
                }
            }
            if (!wanted)
                game->SetIsIncluded(false);
        }
    }
    std::printf("RETRO_REAL_FILL: %zu included games of the chosen systems have a shard entry under their mapped name, %zu have none; %zu picked\n", withEntry, withoutEntry, picked);
    REQUIRE(picked > 0);

    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Project;
    const auto snapshot = ScrapeSnapshotBuilder::Build(document, request, *table, ScrapeSnapshotBuilder::Purpose::CacheFill, &names);
    REQUIRE(snapshot.has_value());

    const fs::path rawFolder = cacheRoot / "ScreenScraperCache" / "Raw";
    std::set<fs::path> rawBefore;
    if (fs::exists(rawFolder))
        for (const auto& entry : fs::recursive_directory_iterator(rawFolder))
            if (entry.is_regular_file())
                rawBefore.insert(entry.path());

    GDWinHttpClient real;
    GDWindowsLoginStore logins;
    CountingHttp http(&real, maxRequests);
    ScreenScraperSystemClock clock;
    std::atomic<bool> noCancel{false};
    auto services = ScrapeServices::Create(document, *table, http, &logins, clock, &noCancel);
    REQUIRE_MESSAGE(services.has_value(), (services ? "" : services.error().ToString()));
    (*services)->ConnectScreenScraper(&noCancel);
    REQUIRE((*services)->ScreenScraperOn());
    std::printf("RETRO_REAL_FILL: account allows %d threads at once\n", (*services)->UserInfo().maxThreads);

    // Run 1: cancelled after a few results.
    {
        std::atomic<bool> cancel{false};
        CancelAfterSink sink(&cancel, cancelAfter);
        http.Reset();
        ScreenScraperCacheFill fill((*services)->CacheFillInputs());
        const auto result = fill.Run(*snapshot, cancel, &sink);
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
        PrintFill("run 1 (cancelled after ~5)", *result, http);
        CHECK(result->cancelled);
        // The shards on disk load and hold what was answered.
        ScreenScraperCacheStore reloaded(cacheRoot);
        std::size_t entries = 0;
        for (const RetroSystemInfo& info : table->Systems())
        {
            auto shard = reloaded.Shard(info.id);
            REQUIRE(shard.has_value());
            CHECK((*shard)->LoadError() == nullptr);
        }
        for (const std::string& id : systemIds)
            entries += (*reloaded.Shard(id))->Size();
        std::printf("RETRO_REAL_FILL: after the cancel the shards of the chosen systems load, %zu entries\n", entries);
    }
    // Run 2: resumes with the rest.
    {
        http.Reset();
        ScreenScraperCacheFill fill((*services)->CacheFillInputs());
        const auto result = fill.Run(*snapshot, noCancel, nullptr);
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
        PrintFill("run 2 (resumed)", *result, http);
        CHECK_FALSE(result->cancelled);
    }
    // Run 3: nothing left.
    {
        http.Reset();
        ScreenScraperCacheFill fill((*services)->CacheFillInputs());
        const auto result = fill.Run(*snapshot, noCancel, nullptr);
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
        PrintFill("run 3 (again)", *result, http);
        CHECK(result->counts.toFetch == 0);
        CHECK(http.Attempts() == 0);
    }

    // The raw answers that were saved: sizes, and that the dropped lists are not in them.
    std::size_t files = 0;
    std::uint64_t total = 0;
    std::uint64_t biggest = 0;
    std::size_t withDropped = 0;
    if (fs::exists(rawFolder))
        for (const auto& entry : fs::recursive_directory_iterator(rawFolder))
        {
            if (!entry.is_regular_file() || rawBefore.contains(entry.path()))
                continue;
            ++files;
            const std::uint64_t size = entry.file_size();
            total += size;
            biggest = std::max(biggest, size);
            std::ifstream in(entry.path(), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (text.find("\"hacks\"") != std::string::npos || text.find("\"roms\"") != std::string::npos)
                ++withDropped;
        }
    std::printf("RETRO_REAL_FILL raw files saved: %zu, %llu bytes in all, biggest %llu bytes, %zu still hold hacks or roms\n", files, static_cast<unsigned long long>(total),
                static_cast<unsigned long long>(biggest), withDropped);
    CHECK(withDropped == 0);
}
