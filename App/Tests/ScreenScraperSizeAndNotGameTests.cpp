// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "Scraper/Scrape/RomSizeReader.h"
#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Scraper/ScreenScraper/ScreenScraperParser.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"
#include "Support/TestBytes.h"
#include "Support/TestScrapeFixture.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestZipWriter.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::atomic<int> s_sizeReads{0};

std::uint64_t CountingSize(const std::filesystem::path& sourceFolder, const std::string& systemFolder, const std::string& romPath)
{
    ++s_sizeReads;
    return RomSizeReader::Read(sourceFolder, systemFolder, romPath);
}

std::string Bytes(std::size_t size)
{
    return std::string(size, 'x');
}

std::string Zip(const std::vector<std::pair<std::string, std::size_t>>& files)
{
    std::vector<TestZipItem> items;
    items.push_back({"folder/", {}, true});
    for (const auto& [name, size] : files)
        items.push_back({name, std::vector<std::byte>(size, std::byte{'z'}), false, true});
    const std::vector<std::byte> zip = TestZipWriter::Build(items);
    return std::string(reinterpret_cast<const char*>(zip.data()), zip.size());
}

// The made-up answer with the given text in place of its "notgame" member.
std::string Answer(const std::string& member)
{
    std::string text = TestScreenScraperAnswers::GameInfo();
    const std::string original = R"("notgame":"false",)";
    const std::size_t at = text.find(original);
    REQUIRE(at != std::string::npos);
    return text.replace(at, original.size(), member);
}

const std::string NotAGame = R"("notgame":"true",)";

// A project with one ScreenScraper box slot and games whose ROMs are in a folder source.
struct Fixture
{
    explicit Fixture(const std::string& name) : fixture(name)
    {
        source = fixture.project.AddFolder("Roms", "files", true, false);
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper();
    }

    // A game whose ROM (in files/snes) holds `content`.
    RetroGame* Add(const std::string& name, const std::string& file, const std::string& content)
    {
        RetroGame* game = fixture.AddGame(name);
        game->SetRomPath("./" + file);
        game->SetSourceForRomRef(GenericData::ObjectRef{source->Id(), nullptr});
        TestImportProject::WriteFile(fixture.project.FilesRoot() / "snes" / file, content);
        return game;
    }

    // An entry of the snes shard, as an earlier run would have left it.
    void Known(ScreenScraperCacheGame entry)
    {
        auto shard = fixture.shards->Shard("snes");
        REQUIRE(shard.has_value());
        (*shard)->ReplaceEntry(std::move(entry));
    }

    // Answers for any query; `notGameRom` gets an answer that says it is not a game.
    void Route(const std::string& notGameRom = {})
    {
        fixture.RouteScreenScraperAnswers();
        // A later route wins.
        if (!notGameRom.empty())
            fixture.http.Route("romnom=" + notGameRom, TestScrapeHttp::Answer(200, Answer(NotAGame)));
    }

    ScrapeRunResult Run()
    {
        ScrapeEngineOptions options = TestScrapeFixture::Options(1);
        options.readRomSize = &CountingSize;
        ScrapeEngine engine(fixture.Inputs(), options);
        auto run = engine.Run(fixture.Snapshot(), fixture.neverCancel, nullptr);
        REQUIRE(run.has_value());
        return std::move(*run);
    }

    ScreenScraperCacheFillResult Fill(bool refresh = false)
    {
        auto snapshot = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::CacheFill);
        REQUIRE(snapshot.has_value());
        ScreenScraperCacheFillOptions options;
        options.engine = TestScrapeFixture::Options(1);
        options.engine.readRomSize = &CountingSize;
        options.refreshOlder = refresh;
        options.refreshDays = 1000;
        ScreenScraperCacheFillInputs inputs;
        inputs.screenScraper = fixture.screenScraper.get();
        inputs.throttle = &fixture.throttle;
        inputs.screenScraperMaxThreads = 4;
        inputs.screenScraperCache = fixture.shards.get();
        inputs.cacheRoot = fixture.cacheRoot;
        ScreenScraperCacheFill fill(inputs, options);
        auto result = fill.Run(*snapshot, fixture.neverCancel, nullptr);
        REQUIRE(result.has_value());
        return std::move(*result);
    }

    // The jeuInfos request for a ROM name.
    std::string Request(const std::string& romName) const
    {
        for (const std::string& url : fixture.http.Urls())
            if (url.find("jeuInfos.php") != std::string::npos && url.find("romnom=" + romName) != std::string::npos)
                return url + "&";
        return {};
    }

    TestScrapeFixture fixture;
    RetroFolderSource* source = nullptr;
};

} // namespace

TEST_CASE("ROM size: a plain file, a zip with one file, a zip with several, and a file that is not there")
{
    TestFolder folder("RomSize");
    const std::filesystem::path root = folder.Path() / "share";
    TestImportProject::WriteFile(root / "roms" / "snes" / "Plain.sfc", Bytes(1234));
    TestImportProject::WriteFile(root / "roms" / "snes" / "sub" / "One.ZIP", Zip({{"One.sfc", 5000}}));
    const std::string several = Zip({{"a.bin", 10}, {"b.bin", 20}});
    TestImportProject::WriteFile(root / "roms" / "snes" / "Several.zip", several);
    TestImportProject::WriteFile(root / "roms" / "snes" / "Broken.zip", Bytes(77));

    // The share layout <root>/roms/<system>.
    CHECK(RomSizeReader::Read(root, "snes", "./Plain.sfc") == 1234);
    CHECK(RomSizeReader::Read(root, "snes", "./sub/One.ZIP") == 5000);
    CHECK(RomSizeReader::Read(root, "snes", "Several.zip") == several.size());
    CHECK(RomSizeReader::Read(root, "snes", "./Broken.zip") == 77);
    // The plain layout <root>/<system>.
    CHECK(RomSizeReader::Read(root / "roms", "snes", "./Plain.sfc") == 1234);

    CHECK(RomSizeReader::Read(root, "snes", "./Gone.sfc") == 0);
    CHECK(RomSizeReader::Read(root / "nowhere", "snes", "./Plain.sfc") == 0);
    CHECK(RomSizeReader::Read({}, "snes", "./Plain.sfc") == 0);
    CHECK(RomSizeReader::Read(root, "snes", "") == 0);
}

TEST_CASE("A lookup sends romtaille: the file, the only file in a zip, the whole zip with several; none when the file is gone")
{
    Fixture test("SizeSent");
    test.Add("Plain", "Plain.sfc", Bytes(1234));
    test.Add("One", "One.zip", Zip({{"One.sfc", 5000}}));
    const std::string several = Zip({{"a.bin", 10}, {"b.bin", 20}});
    test.Add("Several", "Several.zip", several);
    test.Add("Gone", "Gone.sfc", Bytes(9));
    std::filesystem::remove(test.fixture.project.FilesRoot() / "snes" / "Gone.sfc");
    // A game that comes from no source.
    test.fixture.AddGame("Nowhere");
    test.Route();

    s_sizeReads = 0;
    (void)test.Run();
    CHECK(s_sizeReads == 5);
    CHECK(test.Request("Plain.sfc").find("&romtaille=1234&") != std::string::npos);
    CHECK(test.Request("One.zip").find("&romtaille=5000&") != std::string::npos);
    CHECK(test.Request("Several.zip").find("&romtaille=" + std::to_string(several.size()) + "&") != std::string::npos);
    REQUIRE_FALSE(test.Request("Gone.sfc").empty());
    CHECK(test.Request("Gone.sfc").find("romtaille") == std::string::npos);
    REQUIRE_FALSE(test.Request("Nowhere.sfc").empty());
    CHECK(test.Request("Nowhere.sfc").find("romtaille") == std::string::npos);
}

TEST_CASE("No ROM is looked at for an answer from the cache, nor for a lookup by game id")
{
    Fixture test("SizeNotRead");
    test.Add("Cached", "Cached.sfc", Bytes(100));
    RetroGame* byId = test.Add("By Id", "ById.sfc", Bytes(100));
    byId->SetScreenScraperId(4242);
    test.Known(TestScrapeFixture::ShardEntryWithBox("Cached", "12345", "4"));
    test.Route();

    s_sizeReads = 0;
    (void)test.Run();
    CHECK(s_sizeReads == 0);
    CHECK(test.fixture.http.Count("jeuInfos.php") == 1);
    CHECK(test.fixture.http.Count("romtaille") == 0);
}

TEST_CASE("The parser reads notgame as a string or a boolean; absent is unknown")
{
    const auto flag = [](const std::string& member) {
        const auto info = ScreenScraperParser::ParseGameInfo(Answer(member));
        REQUIRE(info.has_value());
        return info->notGame;
    };
    CHECK(flag(NotAGame) == std::optional<bool>(true));
    CHECK(flag(R"("notgame":"false",)") == std::optional<bool>(false));
    CHECK(flag(R"("notgame":true,)") == std::optional<bool>(true));
    CHECK(flag(R"("notgame":false,)") == std::optional<bool>(false));
    CHECK_FALSE(flag("").has_value());
    CHECK_FALSE(flag(R"("notgame":"",)").has_value());
}

TEST_CASE("A scrape names the games marked as not a game, for fresh answers and for stored ones")
{
    Fixture test("NotGameScrape");
    test.Add("Demo Disc", "Demo.sfc", Bytes(10));
    test.Add("Real Game", "Real.sfc", Bytes(10));
    // Answered from the cache: the flag comes from the stored answer, and no request is made for it.
    test.Add("Stored Demo", "Stored.sfc", Bytes(10));
    test.Known(TestScrapeFixture::ShardEntryWithBox("Stored Demo", "900", "4"));
    REQUIRE(ScreenScraperRawStore::Save(test.fixture.cacheRoot, "snes", "900", Answer(NotAGame)).has_value());
    test.Route("Demo.sfc");

    const ScrapeRunResult first = test.Run();
    CHECK(test.fixture.http.Count("jeuInfos.php") == 2);
    REQUIRE(first.notGames.size() == 2);
    CHECK(first.notGames[0].gameName == "Demo Disc");
    CHECK(first.notGames[0].systemId == "snes");
    CHECK(first.notGames[1].gameName == "Stored Demo");
    // Nothing is switched off or skipped because of it.
    CHECK(TestScrapeFixture::Count(first, ScrapeOutcome::Failed) == 0);
    CHECK(TestScrapeFixture::Count(first, ScrapeOutcome::Skipped) == 0);
    CHECK(ScrapeLogText::StatusLine("Scrape", first).find("; 2 marked as not a game") != std::string::npos);
    const std::string report = ScrapeReport::Text(first, "Example", "2027-01-01T00:00:00Z");
    CHECK(report.find("Marked as not a game: 2\n") != std::string::npos);
    CHECK(report.find("=== MARKED AS NOT A GAME ===") != std::string::npos);
    CHECK(report.find("  Demo Disc [snes]\n") != std::string::npos);
}

TEST_CASE("Without a game that is not a game neither the summary nor the report says anything of it")
{
    Fixture test("NotGameNone");
    test.Add("Real Game", "Real.sfc", Bytes(10));
    test.Route();
    const ScrapeRunResult run = test.Run();
    CHECK(run.notGames.empty());
    CHECK(ScrapeLogText::StatusLine("Scrape", run).find("not a game") == std::string::npos);
    CHECK(ScrapeReport::Text(run, "Example", "now").find("not a game") == std::string::npos);
    CHECK(ScrapeReport::Text(run, "Example", "now").find("NOT A GAME") == std::string::npos);
}

TEST_CASE("The cache fill names the games marked as not a game: asked about now, and already known (from the stored answer)")
{
    Fixture test("NotGameFill");
    test.Add("Demo Disc", "Demo.sfc", Bytes(10));
    test.Add("Real Game", "Real.sfc", Bytes(10));
    // Known before, with a stored answer that says so and with none.
    test.Add("Old Demo", "OldDemo.sfc", Bytes(10));
    test.Add("Old Unknown", "OldUnknown.sfc", Bytes(10));
    test.Known(TestScrapeFixture::ShardEntryWithBox("Old Demo", "900", "4"));
    test.Known(TestScrapeFixture::ShardEntryWithBox("Old Unknown", "901", "4"));
    REQUIRE(ScreenScraperRawStore::Save(test.fixture.cacheRoot, "snes", "900", Answer(NotAGame)).has_value());
    test.Route("Demo.sfc");

    s_sizeReads = 0;
    const ScreenScraperCacheFillResult fill = test.Fill();
    CHECK(s_sizeReads == 2);
    CHECK(fill.counts.alreadyKnown == 2);
    REQUIRE(fill.notGames.size() == 2);
    CHECK(fill.notGames[0].gameName == "Demo Disc");
    CHECK(fill.notGames[1].gameName == "Old Demo");
    CHECK(fill.ToRunResult().notGames.size() == 2);
    CHECK(ScrapeLogText::FillStatusLine("Fill", fill).find("; 2 marked as not a game") != std::string::npos);
    CHECK(ScrapeLogText::Fill("Fill", fill, nullptr, "ScrapeReport.txt").find("\n  report: ScrapeReport.txt") != std::string::npos);
    const std::string report = ScrapeReport::FillText(fill, "Example", "2027-01-01T00:00:00Z");
    CHECK(report.find("Marked as not a game: 2\n") != std::string::npos);
    CHECK(report.find("  Demo Disc [snes]\n  Old Demo [snes]\n") != std::string::npos);
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(report));

    // Again: everything is known now, and the fresh answers of the first fill were stored (both made-up games share one id, so the later one stands).
    s_sizeReads = 0;
    const ScreenScraperCacheFillResult again = test.Fill();
    CHECK(s_sizeReads == 0);
    CHECK(again.counts.toFetch == 0);
    CHECK_FALSE(again.notGames.empty());
}
