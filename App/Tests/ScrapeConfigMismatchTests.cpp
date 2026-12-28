// A slot whose image no longer fits the configuration is scraped again (Docs/Design/Scraping.md, "When a slot needs a scrape").
// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Data/Mix/MixData.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "EnumTypeHandler.h"
#include "GDRegistry.h"
#include "GDSetPropertyCommand.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Media/MediaCellBuilder.h"
#include "Scraper/Media/MissingMediaIndex.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Support/TestPng.h"
#include "Support/TestScrapeFixture.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

template <class T>
T* Find(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    FAIL("a child is missing");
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

// What a node holds, as one text: for comparing before and after.
std::string Describe(const ScraperGameMedia& node)
{
    return std::string(node.Name()) + "|" + node.StorageLocation() + "|" + node.Crc() + "|" + node.SourceUrl() + "|" + std::to_string(static_cast<int>(node.Source())) +
           "|" + std::to_string(static_cast<int>(node.MediaType())) + "|" + std::to_string(node.FileSize()) + (node.Locked() ? "|locked" : "");
}

// One game, one slot, LaunchBox and ScreenScraper both answer (the made-up data).
struct Pipe
{
    explicit Pipe(const std::string& name, ImageSource source = ImageSource::ScreenScraperOnly, const std::string& gameName = "Mystic Quest") : fixture(name)
    {
        game = fixture.AddGame(gameName);
        slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, source);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteLaunchBoxImages();
        fixture.RouteScreenScraperAnswers();
    }

    ScraperGame* ScrapedGame()
    {
        ScrapedData* scraped = Find<ScrapedData>(*Find<ScraperData>(*fixture.project.Document().Root()));
        for (const auto& system : scraped->Children())
            for (const auto& child : system->Children())
                if (auto* found = dynamic_cast<ScraperGame*>(child.get()); found != nullptr && found->GameRef().id == game->Id())
                    return found;
        return nullptr;
    }

    std::vector<ScraperGameMedia*> Nodes()
    {
        std::vector<ScraperGameMedia*> nodes;
        if (ScraperGame* scraped = ScrapedGame())
            for (const auto& child : scraped->Children())
                if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()))
                    nodes.push_back(media);
        return nodes;
    }

    ScrapeApplyReport Apply(const ScrapeRunResult& run)
    {
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache, "Scrape test");
        REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
        return *applied;
    }

    // A normal scrape of the whole project, applied.
    ScrapeRunResult ScrapeAndApply(ScrapeApplyReport* report = nullptr)
    {
        const ScrapeSnapshot snapshot = fixture.Snapshot();
        ScrapeRunResult run = fixture.Run(snapshot);
        const ScrapeApplyReport applied = Apply(run);
        if (report != nullptr)
            *report = applied;
        return run;
    }

    // Changes a property of a configuration the way the editor does: one command on the document's stack.
    void SetThroughStack(GDObject& object, const std::string& property, const std::string& entry)
    {
        const DDProperty* found = object.FindProperty(property);
        REQUIRE(found != nullptr);
        const auto* handler = dynamic_cast<const EnumTypeHandler*>(found->Handler());
        REQUIRE(handler != nullptr);
        REQUIRE(handler->ValueOf(entry).has_value());
        auto command = GDSetPropertyCommand::Create(object, property, Value(*found->Handler(), *handler->ValueOf(entry)));
        REQUIRE(command.has_value());
        fixture.project.Stack().Execute(std::move(*command));
    }

    std::size_t UndoCount() { return fixture.project.Stack().Count(); }

    TestScrapeFixture fixture;
    RetroGame* game = nullptr;
    ScraperGameMediaConfig* slot = nullptr;
};

} // namespace

TEST_CASE("A slot narrowed to LaunchBox only replaces its ScreenScraper image in one undo step, and undo brings the old image back")
{
    Pipe pipe("MismatchNarrow");
    ScrapeApplyReport first;
    pipe.ScrapeAndApply(&first);
    REQUIRE(first.gameMediaCreated == 1);
    REQUIRE(pipe.Nodes().size() == 1);
    CHECK(pipe.Nodes()[0]->Source() == MediaSource::ScreenScraper);
    const std::string before = Describe(*pipe.Nodes()[0]);

    // Nothing to do while the configuration still allows the image.
    const ScrapeSnapshot unchanged = pipe.fixture.Snapshot();
    CHECK(unchanged.SlotCount() == 0);
    CHECK(unchanged.slotsSatisfied == 1);
    CHECK(unchanged.slotsMismatched == 0);

    pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
    const std::size_t undoBefore = pipe.UndoCount();
    const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
    REQUIRE(snapshot.SlotCount() == 1);
    CHECK(snapshot.slotsMismatched == 1);
    CHECK(snapshot.slotsSatisfied == 0);
    const ScrapeSlot& work = snapshot.systems[0].games[0].slots[0];
    CHECK(work.mismatchReason == "source ScreenScraper no longer allowed");
    CHECK(work.staleNodeId == pipe.Nodes()[0]->Id());

    const ScrapeRunResult run = pipe.fixture.Run(snapshot);
    REQUIRE(run.slots.size() == 1);
    const ScrapeSlotResult& result = run.slots[0];
    // The cached ScreenScraper file does not fill a LaunchBox only slot: the image comes from LaunchBox.
    CHECK(result.outcome == ScrapeOutcome::Downloaded);
    CHECK(result.record.Source() == MediaSource::LaunchBox);
    CHECK(result.mismatchReason == "source ScreenScraper no longer allowed");
    CHECK(result.staleNodeId == pipe.Nodes()[0]->Id());

    const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
    CHECK(text.find("replaced, source ScreenScraper no longer allowed, now LaunchBox") != std::string::npos);
    const std::string log = ScrapeLogText::Scrape("Scrape Game (Mystic Quest)", run, nullptr, "");
    CHECK(log.find("\n  replaced: Mystic Quest [snes], Box: replaced, source ScreenScraper no longer allowed, now LaunchBox") != std::string::npos);

    const ScrapeApplyReport applied = pipe.Apply(run);
    CHECK(applied.changed);
    CHECK(applied.gameMediaCreated == 1);
    CHECK(applied.staleRemoved == 1);
    CHECK(pipe.UndoCount() == undoBefore + 1);
    // The old node's data is replaced, not duplicated.
    REQUIRE(pipe.Nodes().size() == 1);
    CHECK(pipe.Nodes()[0]->Source() == MediaSource::LaunchBox);
    CHECK(pipe.Nodes()[0]->ConfigRefRef().id == pipe.slot->Id());
    CHECK(fs::exists(pipe.fixture.cacheRoot / "snes" / fs::path(pipe.Nodes()[0]->StorageLocation())));

    // It fits now: the next scrape has nothing to do.
    const ScrapeSnapshot after = pipe.fixture.Snapshot();
    CHECK(after.SlotCount() == 0);
    CHECK(after.slotsSatisfied == 1);

    pipe.fixture.project.Stack().Undo();
    REQUIRE(pipe.Nodes().size() == 1);
    CHECK(Describe(*pipe.Nodes()[0]) == before);
    pipe.fixture.project.Stack().Redo();
    REQUIRE(pipe.Nodes().size() == 1);
    CHECK(pipe.Nodes()[0]->Source() == MediaSource::LaunchBox);
}

TEST_CASE("A LaunchBox image under a LaunchBox only slot is left alone, and widening the source changes nothing")
{
    Pipe pipe("MismatchWiden", ImageSource::LaunchBoxOnly);
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    REQUIRE(pipe.Nodes()[0]->Source() == MediaSource::LaunchBox);
    const std::string before = Describe(*pipe.Nodes()[0]);
    CHECK(pipe.fixture.Snapshot().SlotCount() == 0);

    // The other way round is the narrowing of the test above: LaunchBox no longer allowed.
    pipe.SetThroughStack(*pipe.slot, "Source", "ScreenScraperOnly");
    const ScrapeSnapshot narrowed = pipe.fixture.Snapshot();
    REQUIRE(narrowed.SlotCount() == 1);
    CHECK(narrowed.systems[0].games[0].slots[0].mismatchReason == "source LaunchBox no longer allowed");
    pipe.fixture.project.Stack().Undo();

    for (const char* wider : {"Any", "LaunchBoxFirst", "ScreenScraperFirst"})
    {
        CAPTURE(wider);
        pipe.SetThroughStack(*pipe.slot, "Source", wider);
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsSatisfied == 1);
        CHECK(snapshot.slotsMismatched == 0);
        pipe.fixture.project.Stack().Undo();
    }
    CHECK(Describe(*pipe.Nodes()[0]) == before);
}

TEST_CASE("Any means the project's default source: changing the default to LaunchBox only replaces a ScreenScraper image")
{
    Pipe pipe("MismatchDefault", ImageSource::Any);
    pipe.fixture.config->SetDefaultSource(ImageSource::ScreenScraperOnly);
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    REQUIRE(pipe.Nodes()[0]->Source() == MediaSource::ScreenScraper);
    CHECK(pipe.fixture.Snapshot().SlotCount() == 0);
    pipe.fixture.config->SetDefaultSource(ImageSource::LaunchBoxOnly);
    CHECK(pipe.fixture.Snapshot().SlotCount() == 1);
}

TEST_CASE("A primary type that leaves the chain makes the slot need a scrape; a node whose type equals a fallback's still fits")
{
    Pipe pipe("MismatchType", ImageSource::LaunchBoxFirst);
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    REQUIRE(pipe.Nodes()[0]->MediaType() == GameImageMediaType::BoxFront);

    pipe.SetThroughStack(*pipe.slot, "MediaType", "BoxBack");
    const ScrapeSnapshot changed = pipe.fixture.Snapshot();
    REQUIRE(changed.SlotCount() == 1);
    CHECK(changed.systems[0].games[0].slots[0].mismatchReason == "media type no longer in the chain");
    pipe.fixture.project.Stack().Undo();

    // With the old type as a fallback the same change leaves the node in the chain.
    pipe.fixture.AddGameFallback(*pipe.slot, "Box Front Fallback", GameImageMediaType::BoxFront, ImageSource::Any);
    pipe.SetThroughStack(*pipe.slot, "MediaType", "BoxBack");
    const ScrapeSnapshot fits = pipe.fixture.Snapshot();
    CHECK(fits.SlotCount() == 0);
    CHECK(fits.slotsSatisfied == 1);
}

TEST_CASE("The user's own choices are never replaced by the configuration rule: locked, a file used in place, a pinned record")
{
    SUBCASE("a locked node")
    {
        Pipe pipe("MismatchLocked");
        pipe.ScrapeAndApply();
        REQUIRE(pipe.Nodes().size() == 1);
        pipe.Nodes()[0]->SetLocked(true);
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsLocked == 1);
        CHECK(snapshot.slotsMismatched == 0);
    }
    SUBCASE("a file used in place")
    {
        Pipe pipe("MismatchAbsolute");
        pipe.ScrapeAndApply();
        REQUIRE(pipe.Nodes().size() == 1);
        const fs::path file = pipe.fixture.project.Root() / "mine" / "Box.png";
        fs::create_directories(file.parent_path());
        const std::vector<std::byte> png = TestPng::Build(8, 8);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        pipe.Nodes()[0]->SetStorageLocation(file.generic_string());
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsOwnFile == 1);
        CHECK(snapshot.slotsSatisfied == 1);
        CHECK(snapshot.slotsMismatched == 0);
    }
    SUBCASE("a record pinned as preferred for the slot")
    {
        Pipe pipe("MismatchPinned");
        const ScrapeRunResult first = pipe.ScrapeAndApply();
        REQUIRE(first.slots.size() == 1);
        REQUIRE(first.slots[0].hasRecord);
        {
            MediaCacheStore cache(pipe.fixture.cacheRoot);
            REQUIRE(cache.Load().has_value());
            REQUIRE(cache.SetPreferredForSlot(first.slots[0].record.id, static_cast<std::int32_t>(GameImageMediaType::BoxFront), true));
            REQUIRE(cache.Save().has_value());
        }
        const std::string before = Describe(*pipe.Nodes()[0]);
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        // The builder cannot read the cache; the slot processor keeps the image and says so.
        REQUIRE(snapshot.SlotCount() == 1);
        const std::size_t requests = pipe.fixture.http.Total();
        const ScrapeRunResult run = pipe.fixture.Run(snapshot);
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
        CHECK(run.slots[0].failure == "a record is pinned as the preferred image for this slot");
        CHECK(run.slots[0].staleNodeId.IsNull());
        CHECK(run.counts.kept == 1);
        CHECK(pipe.fixture.http.Total() == requests);
        const std::size_t undoBefore = pipe.UndoCount();
        CHECK_FALSE(pipe.Apply(run).changed);
        CHECK(pipe.UndoCount() == undoBefore);
        CHECK(Describe(*pipe.Nodes()[0]) == before);
    }
}

namespace
{

constexpr const char* ScreenScraperNotFound = "Erreur : Jeu non trouv\xC3\xA9 !";

std::string BytesOf(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// A game with a ScreenScraper image in place and its slot narrowed to `narrowed`; the node, the file and the cache are noted for the checks that follow.
struct NarrowedSlot
{
    NarrowedSlot(const std::string& name, ImageSource first, ImageSource narrowed, const std::string& gameName) : pipe(name, first, gameName)
    {
        pipe.ScrapeAndApply();
        REQUIRE(pipe.Nodes().size() == 1);
        before = Describe(*pipe.Nodes()[0]);
        nodeId = pipe.Nodes()[0]->Id();
        file = pipe.fixture.cacheRoot / "snes" / fs::path(pipe.Nodes()[0]->StorageLocation());
        REQUIRE(fs::exists(file));
        bytes = BytesOf(file);
        recordsBefore = pipe.fixture.RecordsOnDisk();
        pipe.SetThroughStack(*pipe.slot, "Source", ImageSourceName(narrowed));
        undoBefore = pipe.UndoCount();
    }

    static const char* ImageSourceName(ImageSource source)
    {
        return source == ImageSource::LaunchBoxOnly ? "LaunchBoxOnly" : "ScreenScraperOnly";
    }

    ScrapeRunResult Run()
    {
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        REQUIRE(snapshot.SlotCount() == 1);
        return pipe.fixture.Run(snapshot);
    }

    // The node, its file and the cache are exactly as before the run.
    void CheckUntouched()
    {
        REQUIRE(pipe.Nodes().size() == 1);
        CHECK(Describe(*pipe.Nodes()[0]) == before);
        CHECK(BytesOf(file) == bytes);
        CHECK(pipe.fixture.RecordsOnDisk() == recordsBefore);
    }

    Pipe pipe;
    std::string before;
    UniqueId nodeId;
    fs::path file;
    std::string bytes;
    std::size_t recordsBefore = 0;
    std::size_t undoBefore = 0;
};

} // namespace

TEST_CASE("When the allowed sources have no image the slot is cleared in one undo step, and the cache keeps the old picture")
{
    // The user's case: a ScreenScraper logo in place, the slot set to LaunchBox only, and LaunchBox has nothing for the game (Zeta Quest is not in it).
    NarrowedSlot n("MismatchCleared", ImageSource::ScreenScraperOnly, ImageSource::LaunchBoxOnly, "Zeta Quest");
    const ScrapeRunResult run = n.Run();
    REQUIRE(run.slots.size() == 1);
    const ScrapeSlotResult& result = run.slots[0];
    CHECK(result.outcome == ScrapeOutcome::Cleared);
    CHECK(result.failure == "source ScreenScraper no longer allowed and LaunchBox has no image");
    CHECK(result.staleNodeId == n.nodeId);
    CHECK_FALSE(result.keptOldImage);
    CHECK_FALSE(result.hasRecord);
    CHECK(run.counts.cleared == 1);
    CHECK(run.counts.kept == 0);
    CHECK(run.counts.notFound == 0);
    CHECK(run.counts.failed == 0);

    const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
    CHECK(text.find(": cleared, source ScreenScraper no longer allowed and LaunchBox has no image") != std::string::npos);
    CHECK(text.find("0 replaced, 1 cleared, 0 kept") != std::string::npos);
    const std::string log = ScrapeLogText::Scrape("Scrape Game (Zeta Quest)", run, nullptr, "");
    CHECK(log.find("; 1 cleared") != std::string::npos);
    CHECK(log.find("\n  cleared: Zeta Quest [snes], Box: cleared, source ScreenScraper no longer allowed and LaunchBox has no image") != std::string::npos);
    CHECK(log.find("kept") == std::string::npos);

    const ScrapeApplyReport applied = n.pipe.Apply(run);
    CHECK(applied.changed);
    CHECK(applied.cleared == 1);
    CHECK(applied.staleRemoved == 0);
    CHECK(applied.gameMediaCreated == 0);
    CHECK(n.pipe.UndoCount() == n.undoBefore + 1);
    CHECK(n.pipe.Nodes().empty());
    const std::string applyLog = ScrapeLogText::Scrape("Scrape Game (Zeta Quest)", run, &applied, "");
    CHECK(applyLog.find("1 image(s) cleared (one undo step)") != std::string::npos);
    // The cache is not touched: the old record and file are still an alternative the user can pick by hand.
    CHECK(fs::exists(n.file));
    CHECK(BytesOf(n.file) == n.bytes);
    CHECK(n.pipe.fixture.RecordsOnDisk() == n.recordsBefore);

    // The slot is missing now.
    MissingMediaIndex index(n.pipe.fixture.project.Document(), &n.pipe.fixture.project.Stack());
    CHECK(index.Game(*n.pipe.game).has_value());

    // One undo step restores the node exactly; a redo clears it again.
    n.pipe.fixture.project.Stack().Undo();
    REQUIRE(n.pipe.Nodes().size() == 1);
    CHECK(Describe(*n.pipe.Nodes()[0]) == n.before);
    CHECK(n.pipe.Nodes()[0]->Id() == n.nodeId);
    n.pipe.fixture.project.Stack().Redo();
    CHECK(n.pipe.Nodes().empty());

    // The cleared slot is scraped again like any missing slot; nothing from the cache fills a LaunchBox only slot with the old ScreenScraper file.
    const ScrapeSnapshot again = n.pipe.fixture.Snapshot();
    REQUIRE(again.SlotCount() == 1);
    CHECK(again.slotsMismatched == 0);
    const ScrapeRunResult second = n.pipe.fixture.Run(again);
    REQUIRE(second.slots.size() == 1);
    CHECK(second.slots[0].outcome == ScrapeOutcome::NotFound);
}

TEST_CASE("A source that could not be asked never empties a slot: LaunchBox data not downloaded, a failed download, ScreenScraper off or erroring")
{
    SUBCASE("LaunchBox data not downloaded")
    {
        NarrowedSlot n("MismatchKeptNoLaunchBox", ImageSource::ScreenScraperOnly, ImageSource::LaunchBoxOnly, "Mystic Quest");
        n.pipe.fixture.NoLaunchBox();
        const ScrapeRunResult run = n.Run();
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
        CHECK(run.slots[0].failure.starts_with("LaunchBox could not be asked, the old image stays ("));
        CHECK(run.slots[0].keptOldImage);
        CHECK(run.slots[0].staleNodeId.IsNull());
        CHECK(run.counts.kept == 1);
        CHECK(run.counts.cleared == 0);
        const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
        CHECK(text.find(": kept: LaunchBox could not be asked, the old image stays") != std::string::npos);
        CHECK(text.find("0 replaced, 0 cleared, 1 kept") != std::string::npos);
        const std::string log = ScrapeLogText::Scrape("Scrape Game (Mystic Quest)", run, nullptr, "");
        CHECK(log.find("; 1 kept") != std::string::npos);
        CHECK(log.find("\n  kept: Mystic Quest [snes], Box: kept, source ScreenScraper no longer allowed: LaunchBox could not be asked") != std::string::npos);
        const std::size_t undoBefore = n.pipe.UndoCount();
        CHECK_FALSE(n.pipe.Apply(run).changed);
        CHECK(n.pipe.UndoCount() == undoBefore);
        n.CheckUntouched();
    }
    SUBCASE("the download of the LaunchBox image fails")
    {
        for (const bool serverError : {true, false})
        {
            CAPTURE(serverError);
            NarrowedSlot n(serverError ? "MismatchKeptDownload500" : "MismatchKeptDownloadDown", ImageSource::ScreenScraperOnly, ImageSource::LaunchBoxOnly, "Mystic Quest");
            n.pipe.fixture.http.Route("images.launchbox-app.com", serverError ? TestScrapeHttp::Answer(500, "oops") : TestScrapeHttp::Fail("network down"));
            const ScrapeRunResult run = n.Run();
            REQUIRE(run.slots.size() == 1);
            CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
            CHECK(run.slots[0].failure.starts_with("LaunchBox could not be asked, the old image stays ("));
            CHECK(run.slots[0].staleNodeId.IsNull());
            CHECK_FALSE(n.pipe.Apply(run).changed);
            n.CheckUntouched();
        }
    }
    SUBCASE("ScreenScraper is switched off")
    {
        NarrowedSlot n("MismatchKeptNoScreenScraper", ImageSource::LaunchBoxOnly, ImageSource::ScreenScraperOnly, "Mystic Quest");
        n.pipe.fixture.NoScreenScraper();
        const ScrapeRunResult run = n.Run();
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
        CHECK(run.slots[0].failure.starts_with("ScreenScraper could not be asked, the old image stays ("));
        CHECK(run.counts.cleared == 0);
        CHECK_FALSE(n.pipe.Apply(run).changed);
        n.CheckUntouched();
    }
    SUBCASE("ScreenScraper answers with an error")
    {
        NarrowedSlot n("MismatchKeptSsError", ImageSource::LaunchBoxOnly, ImageSource::ScreenScraperOnly, "Mystic Quest");
        n.pipe.fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(500, std::string("who ") + TestScreenScraperAnswers::UserName));
        const ScrapeRunResult run = n.Run();
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
        CHECK(run.slots[0].failure.starts_with("ScreenScraper could not be asked, the old image stays ("));
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(run.slots[0].failure));
        CHECK_FALSE(n.pipe.Apply(run).changed);
        n.CheckUntouched();
    }
}

TEST_CASE("ScreenScraper only: an answer that the game is not known clears the slot")
{
    NarrowedSlot n("MismatchClearedSs", ImageSource::LaunchBoxOnly, ImageSource::ScreenScraperOnly, "Mystic Quest");
    n.pipe.fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(404, ScreenScraperNotFound));
    const ScrapeRunResult run = n.Run();
    REQUIRE(run.slots.size() == 1);
    CHECK(run.slots[0].outcome == ScrapeOutcome::Cleared);
    CHECK(run.slots[0].failure == "source LaunchBox no longer allowed and ScreenScraper has no image");
    CHECK(n.pipe.Apply(run).cleared == 1);
    CHECK(n.pipe.Nodes().empty());
    CHECK(n.pipe.UndoCount() == n.undoBefore + 1);
    CHECK(fs::exists(n.file));
}

TEST_CASE("A slot that is cleared in a project-wide scrape, with a replaced and an unchanged slot, is one undo step")
{
    // Box: ScreenScraper images in place, then narrowed to LaunchBox only: Mystic Quest has a LaunchBox box (replaced), Zeta Quest has none (cleared).
    // Box2 keeps allowing ScreenScraper: it is not scraped (unchanged).
    Pipe pipe("MismatchProject");
    RetroGame* zeta = pipe.fixture.AddGame("Zeta Quest");
    ScraperGameMediaConfig* second = pipe.fixture.AddSlot("Box2", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    pipe.ScrapeAndApply();
    const auto nodesOf = [&](const RetroGame& game) {
        std::vector<ScraperGameMedia*> found;
        ScrapedData* scraped = Find<ScrapedData>(*Find<ScraperData>(*pipe.fixture.project.Document().Root()));
        for (const auto& system : scraped->Children())
            for (const auto& child : system->Children())
                if (auto* g = dynamic_cast<ScraperGame*>(child.get()); g != nullptr && g->GameRef().id == game.Id())
                    for (const auto& node : g->Children())
                        if (auto* media = dynamic_cast<ScraperGameMedia*>(node.get()))
                            found.push_back(media);
        return found;
    };
    REQUIRE(nodesOf(*pipe.game).size() == 2);
    REQUIRE(nodesOf(*zeta).size() == 2);
    const auto describeAll = [&]() {
        std::string all;
        for (const RetroGame* game : {static_cast<const RetroGame*>(pipe.game), static_cast<const RetroGame*>(zeta)})
            for (const ScraperGameMedia* node : nodesOf(*game))
                all += Describe(*node) + "\n";
        return all;
    };
    const std::string before = describeAll();
    pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
    const std::size_t undoBefore = pipe.UndoCount();

    const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
    CHECK(snapshot.slotsMismatched == 2);
    CHECK(snapshot.slotsSatisfied == 2);
    const ScrapeRunResult run = pipe.fixture.Run(snapshot);
    CHECK(run.counts.cleared == 1);
    CHECK(run.counts.downloaded == 1);
    const ScrapeApplyReport applied = pipe.Apply(run);
    CHECK(applied.cleared == 1);
    CHECK(applied.staleRemoved == 1);
    CHECK(applied.gameMediaCreated == 1);
    CHECK(pipe.UndoCount() == undoBefore + 1);
    CHECK(nodesOf(*pipe.game).size() == 2);
    CHECK(nodesOf(*zeta).size() == 1);
    CHECK(nodesOf(*zeta)[0]->ConfigRefRef().id == second->Id());

    const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
    CHECK(text.find("1 replaced, 1 cleared, 0 kept") != std::string::npos);

    pipe.fixture.project.Stack().Undo();
    CHECK(describeAll() == before);
}

TEST_CASE("A locked node, a file used in place and a pinned record are never cleared, whatever the sources answer")
{
    SUBCASE("a locked node")
    {
        Pipe pipe("MismatchClearLocked", ImageSource::ScreenScraperOnly, "Zeta Quest");
        pipe.ScrapeAndApply();
        REQUIRE(pipe.Nodes().size() == 1);
        pipe.Nodes()[0]->SetLocked(true);
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsLocked == 1);
    }
    SUBCASE("a file used in place")
    {
        Pipe pipe("MismatchClearAbsolute", ImageSource::ScreenScraperOnly, "Zeta Quest");
        pipe.ScrapeAndApply();
        REQUIRE(pipe.Nodes().size() == 1);
        const fs::path file = pipe.fixture.project.Root() / "mine" / "Box.png";
        fs::create_directories(file.parent_path());
        const std::vector<std::byte> png = TestPng::Build(8, 8);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        pipe.Nodes()[0]->SetStorageLocation(file.generic_string());
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsOwnFile == 1);
    }
    SUBCASE("a pinned record keeps its own outcome and reason, even where nothing else is found")
    {
        Pipe pipe("MismatchClearPinned", ImageSource::ScreenScraperOnly, "Zeta Quest");
        const ScrapeRunResult first = pipe.ScrapeAndApply();
        REQUIRE(first.slots.size() == 1);
        {
            MediaCacheStore cache(pipe.fixture.cacheRoot);
            REQUIRE(cache.Load().has_value());
            REQUIRE(cache.SetPreferredForSlot(first.slots[0].record.id, static_cast<std::int32_t>(GameImageMediaType::BoxFront), true));
            REQUIRE(cache.Save().has_value());
        }
        const std::string before = Describe(*pipe.Nodes()[0]);
        pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
        const ScrapeRunResult run = pipe.fixture.Run(pipe.fixture.Snapshot());
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
        CHECK(run.slots[0].failure == "a record is pinned as the preferred image for this slot");
        CHECK(run.counts.cleared == 0);
        CHECK_FALSE(pipe.Apply(run).changed);
        CHECK(Describe(*pipe.Nodes()[0]) == before);
    }
}

TEST_CASE("A node whose file is gone stays a stale node (the old rule), not a mismatch")
{
    Pipe pipe("MismatchStale", ImageSource::ScreenScraperOnly, "Zeta Quest");
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    const fs::path file = pipe.fixture.cacheRoot / "snes" / fs::path(pipe.Nodes()[0]->StorageLocation());
    fs::remove(file);
    const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
    REQUIRE(snapshot.SlotCount() == 1);
    CHECK(snapshot.slotsStale == 1);
    CHECK(snapshot.slotsMismatched == 0);
    CHECK(snapshot.systems[0].games[0].slots[0].mismatchReason.empty());
}

TEST_CASE("The scope of a scrape decides which games are looked at: one game, or the project")
{
    Pipe pipe("MismatchScope", ImageSource::ScreenScraperOnly);
    RetroGame* other = pipe.fixture.AddGame("Zeta Quest");
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");

    const ScrapeSnapshot project = pipe.fixture.Snapshot();
    CHECK(project.slotsMismatched == 2);
    CHECK(project.SlotCount() == 2);

    ScrapeScopeRequest one;
    one.scope = ScrapeScope::Games;
    one.gameIds = {other->Id()};
    const ScrapeSnapshot game = pipe.fixture.Snapshot(one);
    CHECK(game.slotsMismatched == 1);
    REQUIRE(game.SlotCount() == 1);
    CHECK(game.systems[0].games[0].name == "Zeta Quest");
}

TEST_CASE("The resolver marks a resolved image that no longer fits, the cell says why, and the slot is not missing")
{
    Pipe pipe("MismatchResolver");
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    ScrapedSlotResolver resolver(pipe.fixture.project.Document());
    {
        const ResolvedSlots resolved = resolver.ResolveGame(*pipe.game);
        REQUIRE(resolved.slots.size() == 1);
        CHECK(resolved.slots[0].fitsConfig);
        CHECK(resolved.slots[0].configMismatch.empty());
    }
    pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
    resolver.Refresh();
    const ResolvedSlots resolved = resolver.ResolveGame(*pipe.game);
    REQUIRE(resolved.slots.size() == 1);
    CHECK_FALSE(resolved.slots[0].fitsConfig);
    CHECK(resolved.slots[0].configMismatch == "source ScreenScraper no longer allowed");
    CHECK(resolved.slots[0].resolved);
    CHECK_FALSE(resolver.MissingPriority(*pipe.game).has_value());
    MissingMediaIndex index(pipe.fixture.project.Document(), &pipe.fixture.project.Stack());
    CHECK_FALSE(index.Game(*pipe.game).has_value());

    const std::vector<MediaCell> cells = MediaCellBuilder::Build(resolved);
    REQUIRE(cells.size() == 1);
    CHECK_FALSE(cells[0].fitsConfig);
    CHECK(cells[0].resolved);
    CHECK(cells[0].toolTip == "Does not match the configuration: source ScreenScraper no longer allowed. Scrape to replace or clear it.");

    // A locked node is the user's choice and shows no mark.
    pipe.Nodes()[0]->SetLocked(true);
    const ResolvedSlots lockedResolved = resolver.ResolveGame(*pipe.game);
    CHECK(lockedResolved.slots[0].fitsConfig);
    CHECK(MediaCellBuilder::Build(lockedResolved)[0].toolTip.empty());
}

TEST_CASE("A mix input says what it is: its source's name and the mix that uses it, '+n' for more, and the real class name in the tooltip")
{
    TestScrapeFixture fixture("MismatchMixLabel");
    RetroGame* game = fixture.AddGame("Mix Game");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    ScraperData* scraper = Find<ScraperData>(*fixture.project.Document().Root());
    auto* mixData = Find<MixData>(*scraper);
    auto* sources = Find<MixMediaSources>(*mixData);
    auto* logoSource = Make<MixGameMediaSource>(*sources, "Clear Logo Source");
    logoSource->SetMediaType(GameImageMediaType::ClearLogo);
    auto* mix = Make<MixImage>(*mixData, "Marquee Mix");
    TestValues::SetReference(*Make<MixLayer>(*mix, "Logo Layer"), "MediaConfig", *logoSource);
    TestValues::SetReference(*Make<ScraperGameMixConfig>(*fixture.gameConfig, "Marquee"), "Mix", *mix);

    ScrapedSlotResolver resolver(fixture.project.Document());
    ResolvedSlots resolved = resolver.ResolveGame(*game);
    REQUIRE(resolved.slots.size() == 2);
    CHECK(resolved.slots[0].label == "Box");
    CHECK(resolved.slots[1].label == "Clear Logo Source (input of Marquee Mix)");
    CHECK(resolved.slots[1].mixNames == std::vector<std::string>{"Marquee Mix"});
    std::vector<MediaCell> cells = MediaCellBuilder::Build(resolved);
    CHECK(cells[0].toolTip.empty());
    CHECK(cells[1].toolTip == "Clear Logo Source is a MixGameMediaSource: an input of Marquee Mix.");

    // A second and a third mix use it: the first is named, the others counted.
    for (const char* name : {"Second Mix", "Third Mix"})
    {
        auto* more = Make<MixImage>(*mixData, name);
        TestValues::SetReference(*Make<MixLayer>(*more, "Layer"), "MediaConfig", *logoSource);
        TestValues::SetReference(*Make<ScraperGameMixConfig>(*fixture.gameConfig, std::string(name) + " Config"), "Mix", *more);
    }
    resolver.Refresh();
    resolved = resolver.ResolveGame(*game);
    REQUIRE(resolved.slots.size() == 2);
    CHECK(resolved.slots[1].label == "Clear Logo Source (input of Marquee Mix +2)");
    cells = MediaCellBuilder::Build(resolved);
    CHECK(cells[1].toolTip == "Clear Logo Source is a MixGameMediaSource: an input of Marquee Mix, Second Mix, Third Mix.");
}
