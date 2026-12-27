// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <set>

#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "Support/TestPng.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

std::string PngText(int width, int height)
{
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

const char* NotFoundText = "Erreur : Jeu non trouv\xC3\xA9 !";

std::string ReadFile(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void WriteFile(const fs::path& file, const std::string& bytes)
{
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << bytes;
}

std::size_t FilesUnder(const fs::path& folder)
{
    std::size_t count = 0;
    std::error_code ec;
    if (!fs::exists(folder, ec))
        return 0;
    for (const auto& entry : fs::recursive_directory_iterator(folder))
        if (entry.is_regular_file())
            ++count;
    return count;
}

// A server error page that mentions the account (the text the client must not repeat).
std::string ServerError()
{
    return std::string("Erreur serveur for ") + TestScreenScraperAnswers::UserName + " and " + TestScreenScraperAnswers::UserPassword;
}

bool NoLeak(const std::string& text)
{
    return !TestScreenScraperAnswers::LeaksCredential(text) && !ScreenScraperUrl::HasCredentialParameter(text);
}

} // namespace

TEST_CASE("A game ScreenScraper does not know is remembered in the shard and not asked about again")
{
    TestScrapeFixture fixture("ScrapeNotFound");
    fixture.AddGame("Nobody Knows");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(404, NotFoundText));
    const ScrapeSnapshot snapshot = fixture.Snapshot();

    const ScrapeRunResult first = fixture.Run(snapshot);
    CHECK(TestScrapeFixture::Count(first, ScrapeOutcome::NotFound) == 1);
    CHECK(fixture.http.Count("jeuInfos.php") == 1);
    auto shard = fixture.shards->Shard("snes");
    REQUIRE(shard.has_value());
    const ScreenScraperCacheGame* entry = (*shard)->Find("Nobody Knows");
    REQUIRE(entry != nullptr);
    CHECK_FALSE(entry->found);
    CHECK(entry->systemeId.isNull);
    CHECK(fixture.shards->IsAnyDirty() == false);

    const ScrapeRunResult second = fixture.Run(snapshot);
    CHECK(TestScrapeFixture::Count(second, ScrapeOutcome::NotFound) == 1);
    CHECK(fixture.http.Count("jeuInfos.php") == 1);
}

TEST_CASE("A transient ScreenScraper error is retried three times, never cached, and tried again by the next run")
{
    TestScrapeFixture fixture("ScrapeTransient");
    fixture.AddGame("Zeta Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    // Server errors that echo the credentialed command, then the good answer.
    fixture.http.RouteSequence("jeuInfos.php", {TestScrapeHttp::Answer(500, ServerError()),
                                                TestScrapeHttp::Answer(500, ServerError()),
                                                TestScrapeHttp::Answer(500, ServerError()),
                                                TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfo())});
    fixture.http.Route("mediaJeu.php", TestScrapeHttp::Answer(200, PngText(32, 24)));
    const ScrapeSnapshot snapshot = fixture.Snapshot();

    const ScrapeRunResult first = fixture.Run(snapshot);
    CHECK(fixture.http.Count("jeuInfos.php") == 3);
    CHECK(TestScrapeFixture::Count(first, ScrapeOutcome::Failed) == 1);
    const ScrapeSlotResult* failed = TestScrapeFixture::Find(first, "Zeta Quest", "Box");
    REQUIRE(failed != nullptr);
    CHECK_FALSE(failed->failure.empty());
    CHECK(NoLeak(failed->failure));
    for (const std::string& note : first.notes)
        CHECK(NoLeak(note));
    // Not cached: no shard entry, nothing written.
    auto shard = fixture.shards->Shard("snes");
    REQUIRE(shard.has_value());
    CHECK((*shard)->Find("Zeta Quest") == nullptr);
    CHECK(fixture.RecordsOnDisk() == 0);
    CHECK(fixture.http.Count("mediaJeu.php") == 0);

    const ScrapeRunResult second = fixture.Run(snapshot);
    CHECK(fixture.http.Count("jeuInfos.php") == 4);
    CHECK(TestScrapeFixture::Count(second, ScrapeOutcome::Downloaded) == 1);
}

TEST_CASE("A daily quota switches ScreenScraper off for the rest of the run and LaunchBox goes on")
{
    for (const int workers : {1, 4})
    {
        CAPTURE(workers);
        TestScrapeFixture fixture("ScrapeQuota");
        fixture.AddGame("Mystic Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperFirst);
        fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperFirst);
        fixture.AddGame("Zeta Quest");
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(430, "Erreur : quota " + std::string(TestScreenScraperAnswers::EchoedCommand())));
        fixture.RouteLaunchBoxImages();
        class Sink : public ScrapeProgressSink
        {
        public:
            void OnNote(const std::string& text) override
            {
                const std::scoped_lock lock(mutex);
                notes.push_back(text);
            }
            std::mutex mutex;
            std::vector<std::string> notes;
        } sink;
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), workers, nullptr, &sink);
        // Mystic Quest: both slots come from LaunchBox. Zeta Quest is not there: its slots fail with the reason.
        CHECK(fixture.http.Count("jeuInfos.php") <= 2);
        CHECK(TestScrapeFixture::Find(run, "Mystic Quest", "Box")->outcome == ScrapeOutcome::Downloaded);
        CHECK(TestScrapeFixture::Find(run, "Mystic Quest", "Box")->record.Source() == MediaSource::LaunchBox);
        CHECK(TestScrapeFixture::Find(run, "Mystic Quest", "Logo")->outcome == ScrapeOutcome::Downloaded);
        CHECK(TestScrapeFixture::Find(run, "Zeta Quest", "Box")->outcome == ScrapeOutcome::Failed);
        CHECK_FALSE(run.screenScraper.enabled);
        CHECK(run.screenScraper.disabledReason.find("quota") != std::string::npos);
        // Said once, to the sink and in the notes.
        std::size_t said = 0;
        for (const std::string& note : sink.notes)
            if (note.find("switched off") != std::string::npos)
                ++said;
        CHECK(said == 1);
        for (const std::string& note : run.notes)
            CHECK(NoLeak(note));
        for (const ScrapeSlotResult& slot : run.slots)
            CHECK(NoLeak(slot.failure));
        CHECK(fixture.throttle.DailyRemaining() == 0);
    }
}

TEST_CASE("A refused login, a closed API and a refused software name also switch ScreenScraper off")
{
    for (const int status : {403, 423, 426})
    {
        CAPTURE(status);
        TestScrapeFixture fixture("ScrapeOff");
        fixture.AddGame("Zeta Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper();
        fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(status, "no"));
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        CHECK_FALSE(run.screenScraper.enabled);
        CHECK(fixture.http.Count("jeuInfos.php") == 1);
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Failed) == 1);
    }
}

TEST_CASE("Download checks: NOMEDIA is not retried, an error page and a truncated image are, nothing is left behind")
{
    TestScrapeFixture fixture("ScrapeChecks");
    fixture.AddGame("Zeta Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfo()));
    // The world entry says NOMEDIA, the us entry is an image that ends too early.
    fixture.http.Route("box-2D(wor)", TestScrapeHttp::Answer(200, "NOMEDIA"));
    fixture.http.Route("box-2D(us)", TestScrapeHttp::Answer(200, PngText(32, 24).substr(0, 60)));
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Zeta Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Failed);
    CHECK(fixture.http.Count("box-2D(wor)") == 1);
    CHECK(fixture.http.Count("box-2D(us)") == 3);
    CHECK(FilesUnder(fixture.cacheRoot / "snes") == 0);
    CHECK(fixture.RecordsOnDisk() == 0);
    CHECK(NoLeak(result->failure));
}

TEST_CASE("An error page is retried at the same address, then the next region is taken")
{
    TestScrapeFixture fixture("ScrapeHtml");
    fixture.AddGame("Zeta Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfo()));
    fixture.http.RouteSequence("box-2D(wor)", {TestScrapeHttp::Answer(200, "<html><body>try later</body></html>"),
                                               TestScrapeHttp::Answer(200, "<html><body>try later</body></html>"),
                                               TestScrapeHttp::Answer(200, "<html><body>try later</body></html>")});
    fixture.http.Route("box-2D(us)", TestScrapeHttp::Answer(200, PngText(32, 24)));
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Zeta Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Downloaded);
    CHECK(result->record.region.text == "us");
    CHECK(fixture.http.Count("box-2D(wor)") == 3);
    CHECK(fixture.http.Count("box-2D(us)") == 1);
    // The us entry's format is jpg: that is the extension, as the source says.
    CHECK(result->record.storageLocation.text == "Zeta Quest/BoxFront.jpg");
}

TEST_CASE("A new file never replaces one that is there: the first free number is taken (_0001)")
{
    TestScrapeFixture fixture("ScrapeNumber");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    WriteFile(fixture.cacheRoot / "snes" / "Mystic Quest" / "BoxFront.png", "an older file");
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->record.storageLocation.text == "Mystic Quest/BoxFront_0001.png");
    CHECK(ReadFile(fixture.cacheRoot / "snes" / "Mystic Quest" / "BoxFront.png") == "an older file");
}

TEST_CASE("Files of several workers never get the same name")
{
    TestScrapeFixture fixture("ScrapeRace");
    fixture.SetRegionPriority({RegionEnum::NorthAmerica, RegionEnum::Europe});
    fixture.AddGame("Mystic Quest");
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.http.Route("a1.png", TestScrapeHttp::Answer(200, PngText(10, 10)));
    fixture.http.Route("a2.png", TestScrapeHttp::Answer(200, PngText(11, 11)));
    fixture.http.Route("a3.jpg", TestScrapeHttp::Answer(200, PngText(12, 12)));
    for (int i = 0; i < 4; ++i)
    {
        auto* slot = fixture.AddSlot("Box " + std::to_string(i), GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        slot->SetRegionOverride(i % 2 == 0 ? RegionEnum::NorthAmerica : RegionEnum::Europe);
    }
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), 4);
    std::set<std::string> locations;
    for (const ScrapeSlotResult& slot : run.slots)
    {
        REQUIRE(slot.hasRecord);
        locations.insert(slot.record.storageLocation.text);
        CHECK(fs::is_regular_file(fixture.cacheRoot / "snes" / slot.record.storageLocation.text));
    }
    // Every distinct record has its own file.
    std::set<std::uint64_t> ids;
    for (const ScrapeSlotResult& slot : run.slots)
        ids.insert(slot.record.id);
    CHECK(locations.size() == ids.size());
}

TEST_CASE("The cache seed: a verified file of the game satisfies the slot with no request")
{
    TestScrapeFixture fixture("ScrapeSeed");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    const ScrapeRunResult first = fixture.Run(snapshot);
    REQUIRE(TestScrapeFixture::Count(first, ScrapeOutcome::Downloaded) == 1);
    const std::size_t requests = fixture.http.Total();

    fixture.http.FailEverything(true);
    const ScrapeRunResult second = fixture.Run(snapshot);
    CHECK(fixture.http.Total() == requests + 0);
    CHECK(TestScrapeFixture::Count(second, ScrapeOutcome::Seeded) == 1);
    CHECK(second.counts.httpRequests == 0);
    CHECK(second.counts.newRecords == 0);
    CHECK(fixture.RecordsOnDisk() == 1);
}

TEST_CASE("The record the user prefers is the seed")
{
    TestScrapeFixture fixture("ScrapeSeedPreferred");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.http.FailEverything(true);
    for (const char* name : {"one.png", "two.png"})
        WriteFile(fixture.cacheRoot / "snes" / "Mystic Quest" / name, PngText(8, 8));
    {
        MediaCacheStore store(fixture.cacheRoot);
        MediaRecord first;
        first.platform = 21;
        first.gameName = CacheString("Mystic Quest");
        first.SetMediaType(GameImageMediaType::BoxFront);
        first.SetSource(MediaSource::LaunchBox);
        first.storageLocation = CacheString("Mystic Quest/one.png");
        first.sourceUrl = CacheString("https://example.invalid/one.png");
        MediaRecord second = first;
        second.storageLocation = CacheString("Mystic Quest/two.png");
        second.sourceUrl = CacheString("https://example.invalid/two.png");
        second.preferredForTypes = {static_cast<std::int32_t>(GameImageMediaType::BoxFront)};
        store.AddRecord(first);
        store.AddRecord(second);
        REQUIRE(store.Save().has_value());
    }
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Seeded);
    CHECK(result->record.storageLocation.text == "Mystic Quest/two.png");
}
