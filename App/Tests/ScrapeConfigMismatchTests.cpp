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

TEST_CASE("When nothing is found from what the configuration allows the old image is kept, byte for byte, and the report says so")
{
    // Zeta Quest is not in the made-up LaunchBox data; ScreenScraper answers for any game.
    Pipe pipe("MismatchKept", ImageSource::ScreenScraperOnly, "Zeta Quest");
    pipe.ScrapeAndApply();
    REQUIRE(pipe.Nodes().size() == 1);
    REQUIRE(pipe.Nodes()[0]->Source() == MediaSource::ScreenScraper);
    const std::string before = Describe(*pipe.Nodes()[0]);
    const fs::path file = pipe.fixture.cacheRoot / "snes" / fs::path(pipe.Nodes()[0]->StorageLocation());
    REQUIRE(fs::exists(file));
    std::ifstream in(file, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    pipe.SetThroughStack(*pipe.slot, "Source", "LaunchBoxOnly");
    const std::size_t undoBefore = pipe.UndoCount();
    const ScrapeSnapshot snapshot = pipe.fixture.Snapshot();
    REQUIRE(snapshot.SlotCount() == 1);
    const ScrapeRunResult run = pipe.fixture.Run(snapshot);
    REQUIRE(run.slots.size() == 1);
    CHECK(run.slots[0].outcome == ScrapeOutcome::Kept);
    CHECK(run.slots[0].failure == "no image from the sources the configuration allows");
    CHECK(run.slots[0].keptOldImage);
    CHECK(run.slots[0].staleNodeId.IsNull());
    CHECK(run.counts.kept == 1);
    CHECK(run.counts.notFound == 0);

    const std::string text = ScrapeReport::Text(run, "Example Project", "2026-01-02T03:04:05");
    CHECK(text.find(": kept: no image from the sources the configuration allows") != std::string::npos);
    CHECK(text.find("1 kept") != std::string::npos);
    const std::string log = ScrapeLogText::Scrape("Scrape Game (Zeta Quest)", run, nullptr, "");
    CHECK(log.find("; 1 kept;") != std::string::npos);
    CHECK(log.find("\n  kept: Zeta Quest [snes], Box: kept, source ScreenScraper no longer allowed: no image from the sources the configuration allows") !=
          std::string::npos);

    const ScrapeApplyReport applied = pipe.Apply(run);
    CHECK_FALSE(applied.changed);
    CHECK(pipe.UndoCount() == undoBefore);
    REQUIRE(pipe.Nodes().size() == 1);
    CHECK(Describe(*pipe.Nodes()[0]) == before);
    std::ifstream again(file, std::ios::binary);
    CHECK(std::string((std::istreambuf_iterator<char>(again)), std::istreambuf_iterator<char>()) == bytes);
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
    CHECK(cells[0].toolTip == "Does not match the configuration: source ScreenScraper no longer allowed. Scrape to replace it.");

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
