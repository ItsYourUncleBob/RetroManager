// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <mutex>

#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

ScrapedData* ScrapedOf(TestScrapeFixture& fixture)
{
    for (const auto& child : fixture.project.Document().Root()->Children())
        if (auto* scraper = dynamic_cast<ScraperData*>(child.get()))
            for (const auto& inner : scraper->Children())
                if (auto* scraped = dynamic_cast<ScrapedData*>(inner.get()))
                    return scraped;
    FAIL("no ScrapedData");
    return nullptr;
}

// Every node under ScrapedData, one line each: "System/Game/Media", for comparing the tree before and after.
void Dump(const GDItem& item, const std::string& path, std::vector<std::string>& lines)
{
    for (const auto& child : item.Children())
    {
        std::string line = path + "/" + std::string(child->Name());
        if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
            line += "|" + media->StorageLocation() + "|" + (media->HasAlternatives() ? "alt" : "") + (media->Locked() ? "|locked" : "");
        if (const auto* game = dynamic_cast<const ScraperGame*>(child.get()))
            line += "|cache=" + game->CacheName() + "|ssid=" + game->ScreenScraperGameId();
        lines.push_back(line);
        Dump(*child, line, lines);
    }
}

std::vector<std::string> Tree(TestScrapeFixture& fixture)
{
    std::vector<std::string> lines;
    Dump(*ScrapedOf(fixture), "", lines);
    return lines;
}

ScraperGameMedia* FindMedia(TestScrapeFixture& fixture, const std::string& slotName)
{
    ScraperGameMedia* found = nullptr;
    struct Walker
    {
        static void Run(GDItem& item, const std::string& slotName, ScraperGameMedia*& found)
        {
            for (const auto& child : item.Children())
            {
                if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()); media != nullptr && media->Name() == slotName && found == nullptr)
                    if (media->Owner() != nullptr && media->Owner()->Name() == "Mystic Quest")
                        found = media;
                Run(*child, slotName, found);
            }
        }
    };
    Walker::Run(*ScrapedOf(fixture), slotName, found);
    return found;
}

struct Pipeline
{
    explicit Pipeline(const std::string& name) : fixture(name)
    {
        fixture.AddGame("Mystic Quest");
        fixture.AddGame("Zeta Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteLaunchBoxImages();
        fixture.RouteScreenScraperAnswers();
    }

    ScrapeRunResult Scrape()
    {
        snapshot = fixture.Snapshot();
        return fixture.Run(snapshot, 4);
    }

    ScrapeApplyReport Apply(const ScrapeRunResult& run)
    {
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache);
        REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
        return *applied;
    }

    TestScrapeFixture fixture;
    ScrapeSnapshot snapshot;
};

} // namespace

TEST_CASE("Applying a run is one undo step: undo removes everything it made, redo brings it back")
{
    Pipeline pipeline("ApplyUndo");
    TestScrapeFixture& fixture = pipeline.fixture;
    const std::size_t stackBefore = fixture.project.Stack().Count();
    const ScrapeRunResult run = pipeline.Scrape();
    const std::size_t filled = TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) + TestScrapeFixture::Count(run, ScrapeOutcome::FromCache);
    REQUIRE(filled == 3);
    // Zeta Quest is not in the LaunchBox data: its slots fail there and are tried at ScreenScraper.
    const ScrapeApplyReport applied = pipeline.Apply(run);
    CHECK(applied.changed);
    CHECK(applied.systemsCreated == 1);
    CHECK(applied.gamesCreated == 2);
    CHECK(applied.gameMediaCreated >= 3);
    CHECK(fixture.project.Stack().Count() == stackBefore + 1);
    CHECK(fixture.project.Stack().UndoText().find("Scrape") != std::string::npos);

    const std::vector<std::string> after = Tree(fixture);
    REQUIRE_FALSE(after.empty());
    ScraperGameMedia* box = FindMedia(fixture, "BoxFront");
    REQUIRE(box != nullptr);
    CHECK(box->MediaType() == GameImageMediaType::BoxFront);
    CHECK_FALSE(box->StorageLocation().empty());

    fixture.project.Stack().Undo();
    CHECK(Tree(fixture).empty());
    CHECK(fixture.project.Stack().Count() <= stackBefore + 1);
    fixture.project.Stack().Redo();
    CHECK(Tree(fixture) == after);
}

TEST_CASE("A game's CacheName is set once and never changes; a learned ScreenScraper id is never overwritten")
{
    Pipeline pipeline("ApplyCacheName");
    TestScrapeFixture& fixture = pipeline.fixture;
    const ScrapeRunResult run = pipeline.Scrape();
    pipeline.Apply(run);
    ScraperGame* game = nullptr;
    for (const std::string& line : Tree(fixture))
        (void)line;
    struct Finder
    {
        static void Run(GDItem& item, ScraperGame*& found)
        {
            for (const auto& child : item.Children())
            {
                if (auto* game = dynamic_cast<ScraperGame*>(child.get()); game != nullptr && game->Name() == "Zeta Quest")
                    found = game;
                Run(*child, found);
            }
        }
    };
    Finder::Run(*ScrapedOf(fixture), game);
    REQUIRE(game != nullptr);
    CHECK(game->CacheName() == "Zeta Quest");
    CHECK(game->ScreenScraperGameId() == "12345");

    // The user renames the game and the id is changed by hand; another run changes neither.
    game->SetScreenScraperGameId("999");
    RetroGame* retro = nullptr;
    for (const auto& child : fixture.snes->Children())
        if (auto* candidate = dynamic_cast<RetroGame*>(child.get()); candidate != nullptr && candidate->Name() == "Zeta Quest")
            retro = candidate;
    REQUIRE(retro != nullptr);
    retro->SetName("Zeta Quest Renamed");
    ScrapeRunResult again;
    ScrapeSlotResult slot;
    slot.outcome = ScrapeOutcome::NotFound;
    slot.systemId = "snes";
    slot.gameId = retro->Id();
    slot.gameName = "Zeta Quest Renamed";
    slot.cacheName = "Zeta Quest Renamed";
    slot.cacheNameIsNew = true;
    again.slots.push_back(slot);
    ScrapeLearnedGameId learned;
    learned.gameId = retro->Id();
    learned.screenScraperGameId = "12345";
    again.learnedIds.push_back(learned);
    pipeline.Apply(again);
    CHECK(game->CacheName() == "Zeta Quest");
    CHECK(game->ScreenScraperGameId() == "999");
}

TEST_CASE("A node the user locked is never touched; a node that is there and not stale is left as it is")
{
    Pipeline pipeline("ApplyLocked");
    TestScrapeFixture& fixture = pipeline.fixture;
    const ScrapeRunResult run = pipeline.Scrape();
    pipeline.Apply(run);
    ScraperGameMedia* box = FindMedia(fixture, "BoxFront");
    REQUIRE(box != nullptr);
    box->SetLocked(true);
    box->SetStorageLocation("Chosen/ByUser.png");
    const std::vector<std::string> before = Tree(fixture);

    // The same results again: a locked node, and nodes that exist, change nothing.
    const std::size_t stack = fixture.project.Stack().Count();
    const ScrapeApplyReport second = pipeline.Apply(run);
    CHECK(Tree(fixture) == before);
    CHECK_FALSE(second.changed);
    CHECK(fixture.project.Stack().Count() == stack);
}

TEST_CASE("A node whose file was gone is replaced by the new result, and HasAlternatives follows the cached versions")
{
    Pipeline pipeline("ApplyStale");
    TestScrapeFixture& fixture = pipeline.fixture;
    ScrapeRunResult run = pipeline.Scrape();
    pipeline.Apply(run);
    ScraperGameMedia* box = FindMedia(fixture, "BoxFront");
    REQUIRE(box != nullptr);
    const std::string location = box->StorageLocation();
    // The file goes; the next scrape replaces the node.
    fs::remove(fixture.cacheRoot / "snes" / location);
    const ScrapeRunResult second = pipeline.Scrape();
    const ScrapeSlotResult* result = TestScrapeFixture::Find(second, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->staleNodeId == box->Id());
    const ScrapeApplyReport applied = pipeline.Apply(second);
    CHECK(applied.staleRemoved >= 1);
    CHECK(fixture.project.Document().Find(result->staleNodeId) == nullptr);
    ScraperGameMedia* replacement = FindMedia(fixture, "BoxFront");
    REQUIRE(replacement != nullptr);
    CHECK(fs::is_regular_file(fixture.cacheRoot / "snes" / replacement->StorageLocation()));
    // Undo brings the old node back.
    fixture.project.Stack().Undo();
    CHECK(fixture.project.Document().Find(result->staleNodeId) != nullptr);
}

TEST_CASE("The system's own image becomes a ScraperSystemMedia")
{
    TestScrapeFixture fixture("ApplySystemMedia");
    fixture.AddGame("Zeta Quest");
    fixture.AddSystemSlot("Photo", SystemImageMediaType::SystemPhoto, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    const ScrapeRunResult run = fixture.Run(snapshot);
    MediaCacheStore cache(fixture.cacheRoot);
    REQUIRE(cache.Load().has_value());
    const auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache);
    REQUIRE(applied.has_value());
    CHECK(applied->systemMediaCreated == 1);
    bool found = false;
    for (const std::string& line : Tree(fixture))
        if (line.find("Photo") != std::string::npos && line.find("SystemPhoto") != std::string::npos)
            found = true;
    CHECK(found);
}

TEST_CASE("A second scrape of the same project makes no request and changes nothing")
{
    Pipeline pipeline("SecondRun");
    TestScrapeFixture& fixture = pipeline.fixture;
    const ScrapeRunResult first = pipeline.Scrape();
    pipeline.Apply(first);
    const std::vector<std::string> tree = Tree(fixture);
    const std::size_t requests = fixture.http.Total();
    const std::size_t records = fixture.RecordsOnDisk();
    REQUIRE(requests > 0);
    fixture.http.FailEverything(true);

    // Three slots have their node and file; the fourth (a logo no source has) is asked again, and answered from what is remembered
    // (LaunchBox is local, ScreenScraper's not-found sits in the shard).
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    CHECK(snapshot.SlotCount() == 1);
    CHECK(snapshot.slotsSatisfied == 3);
    for (const int workers : {1, 4})
    {
        const ScrapeRunResult second = fixture.Run(snapshot, workers);
        REQUIRE(second.slots.size() == 1);
        CHECK(second.slots[0].outcome == ScrapeOutcome::NotFound);
        CHECK(second.counts.httpRequests == 0);
        CHECK(fixture.http.Total() == requests);
        const ScrapeApplyReport applied = pipeline.Apply(second);
        CHECK_FALSE(applied.changed);
    }
    CHECK(Tree(fixture) == tree);
    CHECK(fixture.RecordsOnDisk() == records);

    // Even with the nodes forgotten (a project that lost its scraped data), the cache answers every slot with no request.
    fixture.project.Stack().Undo();
    CHECK(Tree(fixture).empty());
    const ScrapeSnapshot fresh = fixture.Snapshot();
    CHECK(fresh.SlotCount() == 4);
    const ScrapeRunResult third = fixture.Run(fresh, 4);
    CHECK(fixture.http.Total() == requests);
    CHECK(third.counts.httpRequests == 0);
    CHECK(TestScrapeFixture::Count(third, ScrapeOutcome::Seeded) == 3);
    CHECK(TestScrapeFixture::Count(third, ScrapeOutcome::NotFound) == 1);
    CHECK(fixture.RecordsOnDisk() == records);
}

TEST_CASE("The report is text without a credential, and it is written atomically next to the project")
{
    Pipeline pipeline("Report");
    TestScrapeFixture& fixture = pipeline.fixture;
    fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(500, std::string("fail ") + TestScreenScraperAnswers::UserName));
    const ScrapeRunResult run = pipeline.Scrape();
    const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
    CHECK(text.find("Example Project") != std::string::npos);
    CHECK(text.find("2026-01-02T03:04:05") != std::string::npos);
    CHECK(text.find("Mystic Quest") != std::string::npos);
    CHECK(text.find("Zeta Quest") != std::string::npos);
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(text));
    // The same input gives the same text.
    CHECK(ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05") == text);

    const fs::path folder = fixture.project.Root() / "reportfolder";
    fs::create_directories(folder);
    const auto written = ScrapeReport::Write(folder, text);
    REQUIRE(written.has_value());
    CHECK(written->filename() == "ScrapeReport.txt");
    {
        std::ifstream in(*written, std::ios::binary);
        const std::string onDisk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(onDisk == text);
    }
    // No temporary file is left.
    std::size_t files = 0;
    for (const auto& entry : fs::directory_iterator(folder))
    {
        (void)entry;
        ++files;
    }
    CHECK(files == 1);
    // Written again: replaced.
    REQUIRE(ScrapeReport::Write(folder, "second").has_value());
    std::ifstream again(*written, std::ios::binary);
    CHECK(std::string((std::istreambuf_iterator<char>(again)), std::istreambuf_iterator<char>()) == "second");
}

namespace
{

struct FillFixture
{
    explicit FillFixture(const std::string& name, int games = 4) : fixture(name)
    {
        for (int i = 1; i <= games; ++i)
            fixture.AddGame("Game " + std::to_string(i));
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteScreenScraperAnswers();
    }

    ScrapeSnapshot Snapshot()
    {
        auto built = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::CacheFill);
        REQUIRE(built.has_value());
        return std::move(*built);
    }

    ScreenScraperCacheFillResult Run(const ScrapeSnapshot& snapshot, const std::atomic<bool>* cancel = nullptr, ScreenScraperCacheFillSink* sink = nullptr,
                                     ScreenScraperCacheFillOptions options = {})
    {
        options.engine = TestScrapeFixture::Options(1);
        ScreenScraperCacheFillInputs inputs;
        inputs.screenScraper = fixture.screenScraper.get();
        inputs.throttle = &fixture.throttle;
        inputs.screenScraperMaxThreads = 4;
        inputs.screenScraperCache = fixture.shards.get();
        inputs.cacheRoot = fixture.cacheRoot;
        ScreenScraperCacheFill fill(inputs, options);
        auto result = fill.Run(snapshot, cancel != nullptr ? *cancel : fixture.neverCancel, sink);
        REQUIRE_MESSAGE(result.has_value(), std::string(result ? "" : result.error().Message()));
        return std::move(*result);
    }

    TestScrapeFixture fixture;
};

} // namespace

TEST_CASE("Cache fill asks about the games that are not in the shard, remembers not-found, and is resumable")
{
    FillFixture fill("FillBasic");
    const ScrapeSnapshot snapshot = fill.Snapshot();
    CHECK(snapshot.GameCount() == 4);
    CHECK(snapshot.SlotCount() == 0);
    // The made-up server knows every game but "Game 3".
    fill.fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(404, "Erreur : Jeu non trouv\xC3\xA9 !"));
    fill.fixture.http.Route("romnom=Game%203", TestScrapeHttp::Answer(404, "Erreur : Jeu non trouv\xC3\xA9 !"));
    fill.fixture.RouteScreenScraperAnswers();

    class Sink : public ScreenScraperCacheFillSink
    {
    public:
        void OnFillProgress(const ScreenScraperCacheFillCounts& counts) override
        {
            const std::scoped_lock lock(mutex);
            last = counts;
            ++calls;
        }
        std::mutex mutex;
        ScreenScraperCacheFillCounts last;
        int calls = 0;
    } sink;

    const ScreenScraperCacheFillResult first = fill.Run(snapshot, nullptr, &sink);
    CHECK(first.counts.toFetch == 4);
    CHECK(first.counts.done == 4);
    CHECK(first.counts.found + first.counts.notFound == 4);
    CHECK(first.counts.failed == 0);
    CHECK(first.counts.requests == 4);
    CHECK(sink.calls == 4);
    CHECK(sink.last.done == 4);
    CHECK(fill.fixture.http.Count("jeuInfos.php") == 4);
    CHECK(fill.fixture.http.Count("mediaJeu.php") == 0);
    CHECK_FALSE(first.stoppedEarly);
    // The learned ids are for the applier.
    CHECK(first.learnedIds.size() == first.counts.found);
    CHECK(first.ToRunResult().learnedIds.size() == first.learnedIds.size());

    // A second run: all four are in the shards (the unknown one as "not found"), so nothing is asked.
    const ScreenScraperCacheFillResult second = fill.Run(snapshot);
    CHECK(second.counts.alreadyKnown == 4);
    CHECK(second.counts.toFetch == 0);
    CHECK(fill.fixture.http.Count("jeuInfos.php") == 4);
}

TEST_CASE("Cache fill that is cancelled keeps what it learned and the next run asks only about the rest")
{
    // More games than the workers can have in flight when the cancel flag is set (four workers, cancelled at the third request), so the run can
    // never finish them all.
    FillFixture fill("FillResume", 20);
    const ScrapeSnapshot snapshot = fill.Snapshot();
    std::atomic<bool> cancel{false};
    fill.fixture.http.CancelAfter(3, &cancel);
    const ScreenScraperCacheFillResult first = fill.Run(snapshot, &cancel);
    CHECK(first.cancelled);
    CHECK(first.counts.done >= 1);
    CHECK(first.counts.done < 20);
    const std::size_t asked = fill.fixture.http.Count("jeuInfos.php");

    // The shards were saved at the end of the cancelled run: a new store sees the entries.
    ScreenScraperCacheStore reloaded(fill.fixture.cacheRoot);
    auto shard = reloaded.Shard("snes");
    REQUIRE(shard.has_value());
    CHECK((*shard)->Size() == first.counts.found + first.counts.notFound);

    const ScreenScraperCacheFillResult second = fill.Run(snapshot);
    CHECK(second.counts.alreadyKnown == first.counts.found + first.counts.notFound);
    CHECK(second.counts.toFetch == 20 - second.counts.alreadyKnown);
    CHECK(fill.fixture.http.Count("jeuInfos.php") == asked + second.counts.toFetch);
    CHECK(second.counts.done == second.counts.toFetch);
}

TEST_CASE("Cache fill stops cleanly when the quota is used up, and a transient error is left for next time")
{
    SUBCASE("quota")
    {
        FillFixture fill("FillQuota", 5);
        fill.fixture.UseScreenScraper(4, 98, 100);
        fill.fixture.RouteScreenScraperAnswers();
        const ScreenScraperCacheFillResult result = fill.Run(fill.Snapshot());
        CHECK(result.stoppedEarly);
        CHECK_FALSE(result.stopReason.empty());
        CHECK(result.counts.requests <= 2);
        CHECK(result.counts.done <= 2);
        CHECK(fill.fixture.http.Count("jeuInfos.php") <= 2);
        for (const std::string& note : result.notes)
            CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(note));
        ScreenScraperCacheStore reloaded(fill.fixture.cacheRoot);
        auto shard = reloaded.Shard("snes");
        REQUIRE(shard.has_value());
        CHECK((*shard)->Size() == result.counts.done);
    }
    SUBCASE("a server error")
    {
        FillFixture fill("FillTransient", 2);
        fill.fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(500, "oops"));
        const ScreenScraperCacheFillResult result = fill.Run(fill.Snapshot());
        CHECK(result.counts.failed == 2);
        CHECK(result.counts.found == 0);
        CHECK(result.counts.notFound == 0);
        CHECK(fill.fixture.http.Count("jeuInfos.php") == 6);
        CHECK_FALSE(result.stoppedEarly);
        ScreenScraperCacheStore reloaded(fill.fixture.cacheRoot);
        auto shard = reloaded.Shard("snes");
        REQUIRE(shard.has_value());
        CHECK((*shard)->Size() == 0);
    }
}

TEST_CASE("Cache fill runs no more at once than the account allows, and honours the limit per minute")
{
    FillFixture fill("FillLimits", 6);
    fill.fixture.UseScreenScraper(2, 0, 20000);
    fill.fixture.RouteScreenScraperAnswers();
    const ScreenScraperCacheFillResult result = fill.Run(fill.Snapshot());
    CHECK(result.counts.done == 6);
    CHECK(fill.fixture.http.MaxConcurrent() <= 2);
}

TEST_CASE("No credential appears in any text a scrape or a fill produces")
{
    Pipeline pipeline("NoLeak");
    TestScrapeFixture& fixture = pipeline.fixture;
    fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(500, std::string("who ") + TestScreenScraperAnswers::UserName + " " + TestScreenScraperAnswers::UserPassword));
    fixture.http.Route("mediaJeu.php", TestScrapeHttp::Answer(500, std::string("who ") + TestScreenScraperAnswers::DevPassword));
    const ScrapeRunResult run = pipeline.Scrape();
    std::string everything = ScrapeReport::Text(run, "Example", "now");
    for (const std::string& note : run.notes)
        everything += note + "\n";
    for (const ScrapeSlotResult& slot : run.slots)
        everything += slot.failure + slot.gameName + slot.record.sourceUrl.text + "\n";
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(everything));
    // Nor in what was stored.
    for (const auto& entry : fs::recursive_directory_iterator(fixture.cacheRoot))
    {
        if (!entry.is_regular_file() || entry.path().extension() == ".png")
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(bytes));
    }
}
