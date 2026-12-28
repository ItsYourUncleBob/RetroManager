// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Path.h"
#include "Scraper/Pixelcade/PixelcadeAccept.h"
#include "Scraper/Pixelcade/PixelcadeReviewList.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Support/TestPng.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

void WriteMarquee(const fs::path& file, int width, int height)
{
    fs::create_directories(file.parent_path());
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

ScraperGameMedia* FindNode(GDItem& item, const std::string& game, const std::string& nodeName)
{
    for (const auto& child : item.Children())
    {
        if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()))
            if (media->Owner() != nullptr && media->Owner()->Name() == game && media->Name() == nodeName)
                return media;
        if (ScraperGameMedia* found = FindNode(*child, game, nodeName))
            return found;
    }
    return nullptr;
}

std::size_t NodeCount(GDItem& item)
{
    std::size_t count = 0;
    for (const auto& child : item.Children())
        count += (dynamic_cast<ScraperGameMedia*>(child.get()) != nullptr ? 1 : 0) + NodeCount(*child);
    return count;
}

// A project with the Pixelcade marquees of the made-up files in `marquees/`, no LaunchBox and no ScreenScraper (so any request to the network would
// show in `http`), and one slot named "Marquee" of the given source and media type (a node of the slot is named after its media type).
struct Scene
{
    Scene(const std::string& name, const std::vector<std::string>& marquees, ImageSource source = ImageSource::PixelcadeOnly,
          GameImageMediaType type = GameImageMediaType::Marquee)
        : fixture(name)
    {
        folder = fixture.project.Root() / "marquees";
        fs::create_directories(folder);
        for (const std::string& file : marquees)
            WriteMarquee(folder / file, 16, 8);
        fixture.config->SetPixelcadeMarqueesPath(Path::ToUtf8(folder));
        fixture.NoLaunchBox();
        fixture.NoScreenScraper();
        slot = fixture.AddSlot("Marquee", type, source);
    }

    ScrapeRunResult Scrape()
    {
        snapshot = fixture.Snapshot();
        return fixture.Run(snapshot);
    }

    ScrapeApplyReport Apply(const ScrapeRunResult& run)
    {
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache);
        REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
        return *applied;
    }

    ScraperGameMedia* Node(const std::string& game, const std::string& nodeName = "Marquee")
    {
        return FindNode(*fixture.project.Document().Root(), game, nodeName);
    }
    std::string Absolute(const std::string& file) const { return fs::absolute(folder / file).lexically_normal().generic_string(); }

    TestScrapeFixture fixture;
    fs::path folder;
    ScraperGameMediaConfig* slot = nullptr;
    ScrapeSnapshot snapshot;
};

} // namespace

TEST_CASE("A confident match fills the slot with the file where it is: nothing is copied, no cache record, no network")
{
    Scene scene("PixelcadeConfident", {"snes-Mystic Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    const ScrapeRunResult run = scene.Scrape();
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Pixelcade);
    CHECK(result->level == 0);
    REQUIRE(result->hasRecord);
    CHECK(result->record.Source() == MediaSource::Pixelcade);
    CHECK(result->record.MediaType() == GameImageMediaType::Marquee);
    CHECK(result->record.storageLocation.text == scene.Absolute("snes-Mystic Quest.png"));
    CHECK(result->record.imageWidth == 16);
    CHECK(result->record.imageHeight == 8);
    CHECK(result->record.fileSize > 0);
    CHECK(run.counts.pixelcade == 1);
    CHECK(run.counts.pixelcadeToReview == 0);
    CHECK(run.pixelcadeReview.empty());
    CHECK(run.counts.newRecords == 0);
    CHECK(run.counts.filesWritten == 0);
    CHECK(scene.fixture.http.Total() == 0);
    CHECK(scene.fixture.RecordsOnDisk() == 0);
    // Nothing was put into the cache folder but its own files.
    CHECK_FALSE(fs::exists(scene.fixture.cacheRoot / "snes"));

    const std::size_t stack = scene.fixture.project.Stack().Count();
    const ScrapeApplyReport applied = scene.Apply(run);
    CHECK(applied.gameMediaCreated == 1);
    CHECK(scene.fixture.project.Stack().Count() == stack + 1);
    ScraperGameMedia* node = scene.Node("Mystic Quest");
    REQUIRE(node != nullptr);
    CHECK(node->Source() == MediaSource::Pixelcade);
    CHECK(node->StorageLocation() == scene.Absolute("snes-Mystic Quest.png"));
    CHECK(node->MediaType() == GameImageMediaType::Marquee);
    CHECK(node->ConfigRefRef().id == scene.slot->Id());
    CHECK_FALSE(node->Locked());
    CHECK_FALSE(node->HasAlternatives());
    CHECK(node->FileSize() == result->record.fileSize);
    scene.fixture.project.Stack().Undo();
    CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 0);
}

TEST_CASE("A questionable match is not applied: it is listed for review and the chain goes on")
{
    Scene scene("PixelcadeQuestionable", {"snes-Return of Mystic Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    SUBCASE("no fallback: nothing is found, definitively")
    {
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::NotFound);
        CHECK_FALSE(result->hasRecord);
        CHECK(run.counts.pixelcade == 0);
        CHECK(run.counts.pixelcadeToReview == 1);
        REQUIRE(run.pixelcadeReview.size() == 1);
        const PixelcadeReviewEntry& entry = run.pixelcadeReview[0];
        CHECK(entry.systemId == "snes");
        CHECK(entry.gameName == "Mystic Quest");
        CHECK(entry.gameId == result->gameId);
        CHECK(entry.slotId == scene.slot->Id());
        CHECK(entry.slotName == "Marquee");
        CHECK(entry.mediaType == GameImageMediaType::Marquee);
        CHECK(entry.fileName == "snes-Return of Mystic Quest.png");
        CHECK(entry.file == scene.folder / "snes-Return of Mystic Quest.png");
        CHECK(entry.score == doctest::Approx(0.65 + 0.15 * 12.0 / 22.0));
        // Applying the run changes nothing.
        CHECK_FALSE(scene.Apply(run).changed);
        CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 0);
    }
    SUBCASE("a fallback fills the slot and the review entry is still there")
    {
        const fs::path file = scene.fixture.project.Root() / "fallback.png";
        WriteMarquee(file, 8, 8);
        scene.fixture.AddStaticFallback(*scene.slot, "Static", file);
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::StaticFile);
        CHECK(result->level == 1);
        CHECK(run.pixelcadeReview.size() == 1);
    }
}

TEST_CASE("No match, a system without a Pixelcade id: nothing is found, definitively")
{
    Scene scene("PixelcadeNoMatch", {"snes-Mystic Quest.png", "nes-Demo Puzzle.png"});
    scene.fixture.AddGame("Totally Different");
    scene.fixture.AddGame("Demo Puzzle", scene.fixture.nes);
    const ScrapeRunResult run = scene.Scrape();
    const ScrapeSlotResult* none = TestScrapeFixture::Find(run, "Totally Different", "Marquee");
    const ScrapeSlotResult* noId = TestScrapeFixture::Find(run, "Demo Puzzle", "Marquee");
    REQUIRE(none != nullptr);
    REQUIRE(noId != nullptr);
    CHECK(none->outcome == ScrapeOutcome::NotFound);
    // The nes has files in the folder, but the table gives the system no Pixelcade id.
    CHECK(noId->outcome == ScrapeOutcome::NotFound);
    CHECK(run.pixelcadeReview.empty());
    CHECK(run.counts.failed == 0);
    CHECK(scene.fixture.http.Total() == 0);
}

TEST_CASE("A folder that is not set or not there could not be asked: the slot fails with that reason and the run says so")
{
    Scene scene("PixelcadeNotAsked", {"snes-Mystic Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    SUBCASE("not set")
    {
        scene.fixture.config->SetPixelcadeMarqueesPath("");
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Failed);
        CHECK(result->failure.find("Pixelcade") != std::string::npos);
        CHECK(result->failure.find("not set") != std::string::npos);
        bool noted = false;
        for (const std::string& note : run.notes)
            noted = noted || note.find("Pixelcade is not used") != std::string::npos;
        CHECK(noted);
    }
    SUBCASE("not there")
    {
        scene.fixture.config->SetPixelcadeMarqueesPath(Path::ToUtf8(scene.folder / "gone"));
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Failed);
        CHECK(result->failure.find("does not exist") != std::string::npos);
    }
    SUBCASE("a run without a Pixelcade slot does not read the folder at all")
    {
        scene.slot->SetSource(ImageSource::LaunchBoxOnly);
        scene.fixture.config->SetPixelcadeMarqueesPath("");
        const ScrapeRunResult run = scene.Scrape();
        for (const std::string& note : run.notes)
            CHECK(note.find("Pixelcade") == std::string::npos);
    }
}

TEST_CASE("A slot whose image no longer fits: the old image is kept when Pixelcade could not be asked and cleared when it answered nothing")
{
    Scene scene("PixelcadeMismatch", {"snes-Mystic Quest.png"}, ImageSource::LaunchBoxOnly, GameImageMediaType::BoxFront);
    scene.fixture.UseLaunchBox();
    scene.fixture.RouteLaunchBoxImages();
    scene.fixture.AddGame("Mystic Quest");
    // A LaunchBox image first.
    const ScrapeRunResult first = scene.Scrape();
    REQUIRE(TestScrapeFixture::Count(first, ScrapeOutcome::Downloaded) == 1);
    scene.Apply(first);
    ScraperGameMedia* node = scene.Node("Mystic Quest", "BoxFront");
    REQUIRE(node != nullptr);
    const std::string old = node->StorageLocation();

    // The configuration now asks Pixelcade only: the node no longer fits.
    scene.slot->SetSource(ImageSource::PixelcadeOnly);
    SUBCASE("no confident match: cleared")
    {
        fs::remove(scene.folder / "snes-Mystic Quest.png");
        WriteMarquee(scene.folder / "snes-Other Game.png", 16, 8);
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Cleared);
        CHECK(result->failure.find("Pixelcade") != std::string::npos);
        CHECK_FALSE(result->mismatchReason.empty());
        CHECK(scene.Apply(run).cleared == 1);
        CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 0);
    }
    SUBCASE("the folder cannot be read: kept")
    {
        scene.fixture.config->SetPixelcadeMarqueesPath("");
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Kept);
        CHECK(result->keptOldImage);
        CHECK(result->failure.find("Pixelcade could not be asked") != std::string::npos);
        CHECK_FALSE(scene.Apply(run).changed);
        CHECK(scene.Node("Mystic Quest", "BoxFront")->StorageLocation() == old);
    }
    SUBCASE("a confident match replaces it")
    {
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Pixelcade);
        CHECK(result->hasRecord);
        CHECK_FALSE(result->mismatchReason.empty());
        const ScrapeApplyReport applied = scene.Apply(run);
        CHECK(applied.gameMediaCreated == 1);
        CHECK(applied.staleRemoved == 1);
        ScraperGameMedia* replaced = scene.Node("Mystic Quest", "BoxFront");
        REQUIRE(replaced != nullptr);
        CHECK(replaced->Source() == MediaSource::Pixelcade);
        CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 1);
    }
}

TEST_CASE("A Pixelcade node is not the user's own file: the configuration judges it, and it is scraped again when its file is gone")
{
    Scene scene("PixelcadeOwnFile", {"snes-Mystic Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    scene.Apply(scene.Scrape());
    ScraperGameMedia* node = scene.Node("Mystic Quest");
    REQUIRE(node != nullptr);
    REQUIRE(node->Source() == MediaSource::Pixelcade);

    SUBCASE("it fits: satisfied, and not counted as the user's own file")
    {
        const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsSatisfied == 1);
        CHECK(snapshot.slotsOwnFile == 0);
        CHECK(snapshot.slotsMismatched == 0);
    }
    SUBCASE("the configuration stops allowing Pixelcade: it is judged like any scraped image")
    {
        scene.slot->SetSource(ImageSource::LaunchBoxOnly);
        const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
        CHECK(snapshot.slotsOwnFile == 0);
        CHECK(snapshot.slotsMismatched == 1);
        REQUIRE(snapshot.SlotCount() == 1);
        CHECK(snapshot.systems[0].games[0].slots[0].mismatchReason == "source Pixelcade no longer allowed");
    }
    SUBCASE("a local file of the user's keeps being the user's own file")
    {
        node->SetSource(MediaSource::Local);
        const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
        CHECK(snapshot.slotsOwnFile == 1);
        CHECK(snapshot.SlotCount() == 0);
    }
    SUBCASE("its file is gone: the slot is scraped again, and a new file replaces the node")
    {
        fs::remove(scene.folder / "snes-Mystic Quest.png");
        WriteMarquee(scene.folder / "snes-Mystic Quest (Rev A).png", 32, 16);
        const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
        CHECK(snapshot.slotsStale == 1);
        CHECK(snapshot.slotsOwnFile == 0);
        REQUIRE(snapshot.SlotCount() == 1);
        CHECK(snapshot.systems[0].games[0].slots[0].staleNodeId == node->Id());
        const ScrapeRunResult run = scene.Scrape();
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Pixelcade);
        CHECK(result->record.storageLocation.text == scene.Absolute("snes-Mystic Quest (Rev A).png"));
        CHECK(result->record.imageWidth == 32);
        const ScrapeApplyReport applied = scene.Apply(run);
        CHECK(applied.staleRemoved == 1);
        CHECK(applied.gameMediaCreated == 1);
        CHECK(scene.Node("Mystic Quest")->StorageLocation() == scene.Absolute("snes-Mystic Quest (Rev A).png"));
    }
    SUBCASE("its file is gone and no marquee is left: the node goes, as for a scraped image")
    {
        fs::remove(scene.folder / "snes-Mystic Quest.png");
        const ScrapeRunResult run = scene.Scrape();
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::NotFound) == 1);
        CHECK(scene.Apply(run).staleRemoved == 1);
        CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 0);
    }
    SUBCASE("a locked node is never touched, whatever happened to its file")
    {
        node->SetLocked(true);
        fs::remove(scene.folder / "snes-Mystic Quest.png");
        scene.slot->SetSource(ImageSource::LaunchBoxOnly);
        const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
        CHECK(snapshot.SlotCount() == 0);
        CHECK(snapshot.slotsLocked == 1);
    }
    SUBCASE("re-evaluating has nothing to rank in a Pixelcade slot")
    {
        auto built = ScrapeSnapshotBuilder::Build(scene.fixture.project.Document(), {}, scene.fixture.table, ScrapeSnapshotBuilder::Purpose::Reevaluate);
        REQUIRE(built.has_value());
        CHECK(built->SlotCount() == 0);
    }
}

TEST_CASE("A Pixelcade level in a fallback: the primary source is tried first, Pixelcade fills the slot when it has nothing")
{
    Scene scene("PixelcadeFallback", {"snes-Mystic Quest.png"}, ImageSource::LaunchBoxOnly, GameImageMediaType::Marquee);
    scene.fixture.UseLaunchBox();
    scene.fixture.RouteLaunchBoxImages();
    scene.fixture.AddGame("Mystic Quest");
    scene.fixture.AddGameFallback(*scene.slot, "Pixelcade", GameImageMediaType::Marquee, ImageSource::PixelcadeOnly);
    const ScrapeRunResult run = scene.Scrape();
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
    REQUIRE(result != nullptr);
    // The made-up LaunchBox data has no Marquee image for the game.
    CHECK(result->outcome == ScrapeOutcome::Pixelcade);
    CHECK(result->level == 1);
    scene.Apply(run);
    ScraperGameMedia* node = scene.Node("Mystic Quest");
    REQUIRE(node != nullptr);
    CHECK(node->Source() == MediaSource::Pixelcade);
    // It fits: the chain has a level of its type that allows Pixelcade.
    CHECK(scene.fixture.Snapshot().SlotCount() == 0);
    const std::string report = ScrapeReport::Text(run, "Example Project", "now");
    CHECK(report.find("(fallback level 1)") != std::string::npos);
}

TEST_CASE("A system slot that asks Pixelcade finds nothing: Pixelcade has no images of systems")
{
    Scene scene("PixelcadeSystemSlot", {"snes-Mystic Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    scene.fixture.AddSystemSlot("Logo", SystemImageMediaType::SystemLogo, ImageSource::PixelcadeOnly);
    const ScrapeRunResult run = scene.Scrape();
    const ScrapeSlotResult* system = TestScrapeFixture::Find(run, "", "Logo");
    REQUIRE(system != nullptr);
    CHECK(system->outcome == ScrapeOutcome::NotFound);
    CHECK(scene.fixture.http.Total() == 0);
}

TEST_CASE("The scrape report and log say how many marquees matched and which are to review")
{
    Scene scene("PixelcadeReport", {"snes-Mystic Quest.png", "snes-Return of Zeta Quest.png"});
    scene.fixture.AddGame("Mystic Quest");
    scene.fixture.AddGame("Zeta Quest");
    const ScrapeRunResult run = scene.Scrape();
    REQUIRE(run.counts.pixelcade == 1);
    REQUIRE(run.counts.pixelcadeToReview == 1);
    const std::string report = ScrapeReport::Text(run, "Example Project", "now");
    CHECK(report.find("Pixelcade marquees: 1 matched, 1 to review") != std::string::npos);
    CHECK(report.find("Marquee         : Pixelcade      -> " + scene.Absolute("snes-Mystic Quest.png")) != std::string::npos);
    CHECK(report.find("=== PIXELCADE MATCHES TO REVIEW ===") != std::string::npos);
    CHECK(report.find("Zeta Quest [snes]") != std::string::npos);
    CHECK(report.find("snes-Return of Zeta Quest.png (score 0.") != std::string::npos);
    CHECK(report.find(" PC=1 ") != std::string::npos);
    const std::string headline = ScrapeLogText::Headline("Scrape", run);
    CHECK(headline.find("1 Pixelcade marquees matched, 1 to review") != std::string::npos);
    const std::string log = ScrapeLogText::Scrape("Scrape", run, nullptr, {});
    CHECK(log.find("review: Zeta Quest [snes], Marquee: snes-Return of Zeta Quest.png (score 0.") != std::string::npos);
    CHECK(ScrapeLogText::ImageCount(run) == 1);
    // A run without Pixelcade says nothing about it.
    ScrapeRunResult plain;
    CHECK(ScrapeReport::Text(plain, "Example Project", "now").find("Pixelcade") == std::string::npos);
    CHECK(ScrapeLogText::Headline("Scrape", plain).find("Pixelcade") == std::string::npos);
}

TEST_CASE("Accept All takes many entries as ONE undo step, reports the refused ones and still takes the others")
{
    Scene scene("PixelcadeAcceptAll", {"snes-Return of Zeta Quest.png", "snes-Return of Quest Alpha.png", "snes-Return of Quest Beta.png"});
    scene.fixture.AddGame("Zeta Quest");
    scene.fixture.AddGame("Quest Alpha");
    scene.fixture.AddGame("Quest Beta");
    auto list = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
    REQUIRE(list.has_value());
    REQUIRE(list->entries.size() == 3);
    GDDocument& document = scene.fixture.project.Document();
    GDCommandStack& stack = scene.fixture.project.Stack();
    const std::size_t count = stack.Count();

    SUBCASE("every entry, one undo step, and undo takes them all back")
    {
        const PixelcadeAcceptAllResult all = PixelcadeAccept::AcceptAll(document, stack, list->entries);
        REQUIRE(all.results.size() == 3);
        CHECK(all.accepted == 3);
        for (const auto& result : all.results)
        {
            REQUIRE(result.has_value());
            CHECK(result->changed);
            CHECK(result->nodeCreated);
        }
        CHECK(stack.Count() == count + 1);
        CHECK(stack.UndoText().find("Accept 3 Pixelcade Marquees") != std::string::npos);
        CHECK(NodeCount(*document.Root()) == 3);
        for (const char* game : {"Zeta Quest", "Quest Alpha", "Quest Beta"})
        {
            ScraperGameMedia* node = scene.Node(game);
            REQUIRE(node != nullptr);
            CHECK(node->Locked());
            CHECK(node->Source() == MediaSource::Pixelcade);
        }
        stack.Undo();
        CHECK(NodeCount(*document.Root()) == 0);
        stack.Redo();
        CHECK(NodeCount(*document.Root()) == 3);
    }
    SUBCASE("a refused entry is reported and the others still go in")
    {
        // The slot of the second game is locked with another image: that entry is refused.
        const fs::path other = scene.fixture.project.Root() / "elsewhere.png";
        WriteMarquee(other, 8, 8);
        PixelcadeReviewEntry mine = list->entries[1];
        mine.file = other;
        mine.fileName = "elsewhere.png";
        REQUIRE(PixelcadeAccept::Accept(document, stack, mine).has_value());
        const std::size_t before = stack.Count();
        const PixelcadeAcceptAllResult all = PixelcadeAccept::AcceptAll(document, stack, list->entries);
        REQUIRE(all.results.size() == 3);
        CHECK(all.accepted == 2);
        CHECK(all.results[0].has_value());
        REQUIRE_FALSE(all.results[1].has_value());
        CHECK(std::string(all.results[1].error().Message()).find("locked") != std::string::npos);
        CHECK(all.results[2].has_value());
        CHECK(stack.Count() == before + 1);
        CHECK(scene.Node(list->entries[1].gameName)->StorageLocation() == fs::absolute(other).lexically_normal().generic_string());
    }
    SUBCASE("no entries do nothing")
    {
        const PixelcadeAcceptAllResult all = PixelcadeAccept::AcceptAll(document, stack, {});
        CHECK(all.accepted == 0);
        CHECK(all.results.empty());
        CHECK(stack.Count() == count);
    }
}

TEST_CASE("The scrape's log tells where to review Pixelcade matches, only when there are some")
{
    ScrapeRunResult run;
    CHECK(ScrapeLogText::PixelcadeReviewHint(run).empty());
    run.counts.pixelcadeToReview = 1;
    CHECK(ScrapeLogText::PixelcadeReviewHint(run) == "1 Pixelcade marquee to review: Scrape > Review Pixelcade Matches...");
    run.counts.pixelcadeToReview = 12;
    CHECK(ScrapeLogText::PixelcadeReviewHint(run) == "12 Pixelcade marquees to review: Scrape > Review Pixelcade Matches...");
}

TEST_CASE("The review list finds the questionable matches without scraping, and leaves out locked slots and other systems")
{
    Scene scene("PixelcadeReviewList", {"snes-Mystic Quest.png", "snes-Return of Zeta Quest.png", "snes-Return of Quest Alpha.png", "snes-Return of Quest Beta.png"});
    scene.fixture.AddGame("Mystic Quest");
    scene.fixture.AddGame("Zeta Quest");
    scene.fixture.AddGame("Quest Alpha");
    scene.fixture.AddGame("Quest Beta");
    scene.fixture.AddGame("Totally Different");
    scene.fixture.AddGame("Excluded Quest", scene.fixture.snes, false);
    scene.fixture.AddGame("Demo Puzzle", scene.fixture.nes);
    // A second slot that does not ask Pixelcade is no business of the list.
    scene.fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    const std::size_t stack = scene.fixture.project.Stack().Count();

    auto list = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
    REQUIRE(list.has_value());
    CHECK(list->state == PixelcadeIndex::State::Ready);
    CHECK(list->slotsLooked == 5);
    CHECK(list->confident == 1);
    CHECK(list->questionable == 3);
    CHECK(list->noMatch == 1);
    REQUIRE(list->entries.size() == 3);
    CHECK(list->entries[0].gameName == "Zeta Quest");
    CHECK(list->entries[0].fileName == "snes-Return of Zeta Quest.png");
    CHECK(list->entries[0].slotName == "Marquee");
    CHECK(list->entries[0].systemId == "snes");
    CHECK(list->entries[0].score > 0.5);
    CHECK(list->entries[0].score < 0.85);
    // The project did not change, no node was made.
    CHECK(scene.fixture.project.Stack().Count() == stack);
    CHECK(NodeCount(*scene.fixture.project.Document().Root()) == 0);

    SUBCASE("a scope of games")
    {
        ScrapeScopeRequest request;
        request.scope = ScrapeScope::Games;
        request.gameIds = {list->entries[1].gameId};
        auto one = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, request);
        REQUIRE(one.has_value());
        REQUIRE(one->entries.size() == 1);
        CHECK(one->entries[0].gameId == list->entries[1].gameId);
    }
    SUBCASE("a scope of one system")
    {
        ScrapeScopeRequest request;
        request.scope = ScrapeScope::System;
        request.systemId = "nes";
        auto nes = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, request);
        REQUIRE(nes.has_value());
        CHECK(nes->entries.empty());
        CHECK(nes->slotsLooked == 0);
        request.systemId = "gba";
        CHECK_FALSE(PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, request).has_value());
    }
    SUBCASE("an accepted entry is locked, so it is not listed again")
    {
        auto accepted = PixelcadeAccept::Accept(scene.fixture.project.Document(), scene.fixture.project.Stack(), list->entries[0]);
        REQUIRE_MESSAGE(accepted.has_value(), std::string(accepted ? "" : accepted.error().Message()));
        auto again = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
        REQUIRE(again.has_value());
        CHECK(again->entries.size() == 2);
        CHECK(again->locked == 1);
    }
    SUBCASE("a folder that is not set lists nothing and says why")
    {
        scene.fixture.config->SetPixelcadeMarqueesPath("");
        auto none = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
        REQUIRE(none.has_value());
        CHECK(none->state == PixelcadeIndex::State::NotSet);
        CHECK(none->stateText.find("not set") != std::string::npos);
        CHECK(none->entries.empty());
    }
}

TEST_CASE("Accepting a match sets the slot to that file with source Pixelcade, locked, as one undo step that undo takes back whole")
{
    Scene scene("PixelcadeAccept", {"snes-Return of Zeta Quest.png"});
    scene.fixture.AddGame("Zeta Quest");
    scene.fixture.project.Save();
    auto list = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
    REQUIRE(list.has_value());
    REQUIRE(list->entries.size() == 1);
    const PixelcadeReviewEntry entry = list->entries[0];
    GDDocument& document = scene.fixture.project.Document();
    GDCommandStack& stack = scene.fixture.project.Stack();
    REQUIRE_FALSE(document.IsDirty());
    const std::size_t count = stack.Count();

    auto accepted = PixelcadeAccept::Accept(document, stack, entry);
    REQUIRE_MESSAGE(accepted.has_value(), std::string(accepted ? "" : accepted.error().Message()));
    CHECK(accepted->changed);
    CHECK(accepted->nodeCreated);
    CHECK(stack.Count() == count + 1);
    CHECK(stack.UndoText().find("Accept Pixelcade Marquee") != std::string::npos);
    ScraperGameMedia* node = scene.Node("Zeta Quest");
    REQUIRE(node != nullptr);
    CHECK(node->Id() == accepted->nodeId);
    CHECK(node->Source() == MediaSource::Pixelcade);
    CHECK(node->Locked());
    CHECK(node->StorageLocation() == scene.Absolute("snes-Return of Zeta Quest.png"));
    CHECK(node->MediaType() == GameImageMediaType::Marquee);
    CHECK(node->ConfigRefRef().id == scene.slot->Id());
    CHECK(node->Crc().empty());
    CHECK(node->SourceUrl().empty());
    const auto* scraped = dynamic_cast<const ScraperGame*>(node->Owner());
    REQUIRE(scraped != nullptr);
    CHECK(scraped->CacheName() == "Zeta Quest");
    // No cache is needed or touched.
    CHECK_FALSE(fs::exists(scene.fixture.cacheRoot / "MediaCache.dat"));
    CHECK(scene.fixture.RecordsOnDisk() == 0);

    // A scrape leaves it alone.
    const ScrapeSnapshot snapshot = scene.fixture.Snapshot();
    CHECK(snapshot.SlotCount() == 0);
    CHECK(snapshot.slotsLocked == 1);

    // Accepting the same entry again changes nothing.
    auto again = PixelcadeAccept::Accept(document, stack, entry);
    REQUIRE(again.has_value());
    CHECK_FALSE(again->changed);
    CHECK(stack.Count() == count + 1);

    stack.Undo();
    CHECK(NodeCount(*document.Root()) == 0);
    CHECK_FALSE(document.IsDirty());
    stack.Redo();
    CHECK(scene.Node("Zeta Quest") != nullptr);
}

TEST_CASE("Accepting replaces the image of an unlocked node, and is refused where it would override a choice or cannot work")
{
    Scene scene("PixelcadeAcceptRules", {"snes-Return of Zeta Quest.png"});
    scene.fixture.AddGame("Zeta Quest");
    auto list = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
    REQUIRE(list.has_value());
    REQUIRE(list->entries.size() == 1);
    const PixelcadeReviewEntry entry = list->entries[0];
    GDDocument& document = scene.fixture.project.Document();
    GDCommandStack& stack = scene.fixture.project.Stack();

    // The slot has an unlocked node of a scraped image: accepting replaces its fields and locks it.
    const fs::path other = scene.fixture.project.Root() / "elsewhere.png";
    WriteMarquee(other, 8, 8);
    PixelcadeReviewEntry first = entry;
    first.file = other;
    first.fileName = "elsewhere.png";
    REQUIRE(PixelcadeAccept::Accept(document, stack, first).has_value());
    ScraperGameMedia* node = scene.Node("Zeta Quest");
    REQUIRE(node != nullptr);
    node->SetLocked(false);
    node->SetSource(MediaSource::LaunchBox);
    node->SetSourceUrl("https://example.invalid/x.png");
    node->SetCrc("AABBCCDD");
    auto accepted = PixelcadeAccept::Accept(document, stack, entry);
    REQUIRE_MESSAGE(accepted.has_value(), std::string(accepted ? "" : accepted.error().Message()));
    CHECK(accepted->changed);
    CHECK_FALSE(accepted->nodeCreated);
    CHECK(node->Source() == MediaSource::Pixelcade);
    CHECK(node->Locked());
    CHECK(node->StorageLocation() == scene.Absolute("snes-Return of Zeta Quest.png"));
    CHECK(node->SourceUrl().empty());
    CHECK(node->Crc().empty());
    CHECK(NodeCount(*document.Root()) == 1);

    // The slot is locked with this image now; another entry cannot override it.
    const std::size_t count = stack.Count();
    auto refused = PixelcadeAccept::Accept(document, stack, first);
    REQUIRE_FALSE(refused.has_value());
    CHECK(std::string(refused.error().Message()).find("locked") != std::string::npos);
    CHECK(stack.Count() == count);
    CHECK(node->StorageLocation() == scene.Absolute("snes-Return of Zeta Quest.png"));

    PixelcadeReviewEntry gone = entry;
    gone.file = scene.folder / "gone.png";
    CHECK_FALSE(PixelcadeAccept::Accept(document, stack, gone).has_value());
    PixelcadeReviewEntry notAnImage = entry;
    notAnImage.file = scene.folder / "notes.png";
    {
        std::ofstream out(notAnImage.file, std::ios::binary);
        out << "this is not a picture";
    }
    CHECK_FALSE(PixelcadeAccept::Accept(document, stack, notAnImage).has_value());
    PixelcadeReviewEntry noGame = entry;
    noGame.gameId = UniqueId::Generate();
    CHECK_FALSE(PixelcadeAccept::Accept(document, stack, noGame).has_value());
    PixelcadeReviewEntry noSlot = entry;
    noSlot.slotId = UniqueId::Generate();
    CHECK_FALSE(PixelcadeAccept::Accept(document, stack, noSlot).has_value());
    CHECK(stack.Count() == count);
}

TEST_CASE("Listing the review of 5,000 games against 10,000 marquee files [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    constexpr int Games = 5000;
    constexpr int Files = 10000;
    const std::vector<std::string> words = {"alpha", "beta", "gamma", "delta", "quest", "dragon", "knight", "star",   "return", "of",
                                            "the",   "final", "super", "mystic", "zeta", "tower", "island", "legend", "battle", "racer"};
    unsigned state = 777;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    // 3,000 made-up titles; the folder has each of them several times as variants, the games use a title as it is, or with a word before it.
    std::vector<std::string> titles;
    for (int i = 0; i < 3000; ++i)
    {
        std::string text;
        const int count = 2 + static_cast<int>(next() % 3);
        for (int w = 0; w < count; ++w)
            text += (w == 0 ? "" : " ") + words[next() % words.size()];
        titles.push_back(text + " " + std::to_string(i));
    }
    Scene scene("PixelcadePerf", {});
    for (int i = 0; i < Files; ++i)
    {
        const std::string file = "snes-" + titles[i % 3000] + " (v" + std::to_string(i / 3000) + ").png";
        std::ofstream(scene.folder / file, std::ios::binary) << "x";
    }
    RetroSystem* snes = scene.fixture.snes;
    for (int i = 0; i < Games; ++i)
    {
        const std::string& title = titles[next() % 3000];
        const std::string name = (i % 5 == 0 ? "return of " : "") + title;
        scene.fixture.project.AddGame(snes, name, "./" + name + ".sfc");
    }
    const auto started = std::chrono::steady_clock::now();
    auto list = PixelcadeReviewList::Build(scene.fixture.project.Document(), scene.fixture.table, {});
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    REQUIRE(list.has_value());
    std::printf("  review list, %d games, %d marquee files (scan and match): %.3f s (%zu questionable, %zu confident, %zu none)\n", Games, Files, seconds,
                list->questionable, list->confident, list->noMatch);
    CHECK(list->slotsLooked == static_cast<std::size_t>(Games));
}
