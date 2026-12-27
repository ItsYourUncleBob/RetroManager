// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"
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

bool FileOf(const TestScrapeFixture& fixture, const ScrapeSlotResult& result)
{
    std::error_code ec;
    return fs::is_regular_file(fixture.cacheRoot / result.systemId / result.record.storageLocation.text, ec);
}

// A sink that keeps the last numbers and every text it was given.
class RecordingSink : public ScrapeProgressSink
{
public:
    void OnStarted(std::size_t slots, std::size_t games) override
    {
        const std::scoped_lock lock(m_mutex);
        started = slots;
        startedGames = games;
    }
    void OnSlotStarted(const std::string& system, const std::string& game, const std::string& slot) override
    {
        const std::scoped_lock lock(m_mutex);
        texts.push_back(system + game + slot);
        ++slotsStarted;
    }
    void OnSlotFinished(const ScrapeSlotResult& result, const ScrapeCounts& counts) override
    {
        const std::scoped_lock lock(m_mutex);
        texts.push_back(result.failure);
        last = counts;
        ++slotsFinished;
    }
    void OnBytes(std::uint64_t total) override { bytes = total; }
    void OnScreenScraperStatus(const ScrapeScreenScraperStatus& status) override
    {
        const std::scoped_lock lock(m_mutex);
        texts.push_back(status.disabledReason);
        statuses.push_back(status);
    }
    void OnNote(const std::string& text) override
    {
        const std::scoped_lock lock(m_mutex);
        texts.push_back(text);
        notes.push_back(text);
    }

    std::mutex m_mutex;
    std::size_t started = 0;
    std::size_t startedGames = 0;
    std::size_t slotsStarted = 0;
    std::size_t slotsFinished = 0;
    std::atomic<std::uint64_t> bytes{0};
    ScrapeCounts last;
    std::vector<std::string> texts;
    std::vector<std::string> notes;
    std::vector<ScrapeScreenScraperStatus> statuses;
};

} // namespace

TEST_CASE("A LaunchBox image is downloaded into the cache folder of the game and recorded")
{
    TestScrapeFixture fixture("ScrapeLb");
    fixture.SetRegionPriority({RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::World});
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();

    const ScrapeSnapshot snapshot = fixture.Snapshot();
    REQUIRE(snapshot.SlotCount() == 1);
    const ScrapeRunResult run = fixture.Run(snapshot);

    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Downloaded);
    CHECK(result->level == 0);
    CHECK(result->hasRecord);
    CHECK(result->record.Source() == MediaSource::LaunchBox);
    CHECK(result->record.region.text == "United States");
    CHECK(result->record.sourceUrl.text.find("a5.png") != std::string::npos);
    CHECK(result->record.storageLocation.text == "Mystic Quest/BoxFront.png");
    CHECK(result->record.imageWidth == 16);
    CHECK(result->record.fileSize > 0);
    CHECK(result->cacheNameIsNew);
    CHECK(result->cacheName == "Mystic Quest");
    CHECK(FileOf(fixture, *result));
    CHECK(fixture.http.Total() == 1);
    CHECK(run.counts.launchBoxDownloads == 1);
    CHECK(run.counts.newRecords == 1);
    CHECK(fixture.RecordsOnDisk() == 1);
    CHECK(fixture.http.WrongUserAgent("RetroManager").empty());
}

TEST_CASE("Source order: every ImageSource asks the sources in its order")
{
    struct Row
    {
        ImageSource source;
        MediaSource expected;
        std::size_t screenScraperQueries;
    };
    // Mystic Quest is in LaunchBox; Zeta Quest is only on ScreenScraper (the made-up answer).
    const Row rows[] = {
        {ImageSource::LaunchBoxFirst, MediaSource::LaunchBox, 0},
        {ImageSource::ScreenScraperFirst, MediaSource::ScreenScraper, 1},
        {ImageSource::Any, MediaSource::LaunchBox, 0},
        {ImageSource::ScreenScraperOnly, MediaSource::ScreenScraper, 1},
        {ImageSource::LaunchBoxOnly, MediaSource::LaunchBox, 0},
    };
    for (const Row& row : rows)
    {
        CAPTURE(static_cast<int>(row.source));
        TestScrapeFixture fixture("ScrapeOrder");
        fixture.AddGame("Mystic Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, row.source);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteScreenScraperAnswers();
        fixture.RouteLaunchBoxImages();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Downloaded);
        CHECK(result->record.Source() == row.expected);
        CHECK(fixture.http.Count("jeuInfos.php") == row.screenScraperQueries);
    }
}

TEST_CASE("A source that has nothing leaves the slot to the next source")
{
    TestScrapeFixture fixture("ScrapeNext");
    fixture.AddGame("Zeta Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.UseLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    fixture.RouteLaunchBoxImages();
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Zeta Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Downloaded);
    CHECK(result->record.Source() == MediaSource::ScreenScraper);
    CHECK(result->record.region.text == "wor");
    CHECK(result->record.crc.text == "AABBCCDD");
    CHECK(result->record.sourceUrl.isNull);
    CHECK(fixture.http.Count("jeuInfos.php") == 1);
    CHECK(fixture.http.Count("mediaJeu.php") == 1);
    // The URL was built from the entry's own type, the answer's system and game id and the region.
    bool urlSeen = false;
    for (const std::string& url : fixture.http.Urls())
        if (url.find("mediaJeu.php") != std::string::npos)
        {
            urlSeen = true;
            CHECK(url.find("systemeid=4") != std::string::npos);
            CHECK(url.find("jeuid=12345") != std::string::npos);
            CHECK(url.find("box-2D(wor)") != std::string::npos);
        }
    CHECK(urlSeen);
}

TEST_CASE("One ScreenScraper query serves all the slots of a game, with 1 and with 4 workers")
{
    for (const int workers : {1, 4})
    {
        CAPTURE(workers);
        TestScrapeFixture fixture("ScrapeOneQuery");
        fixture.AddGame("Zeta Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.AddSlot("Cart", GameImageMediaType::CartFront, ImageSource::ScreenScraperOnly);
        fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteScreenScraperAnswers();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), workers);
        CHECK(fixture.http.Count("jeuInfos.php") == 1);
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 2);
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::NotFound) == 1);
        const ScrapeSlotResult* cart = TestScrapeFixture::Find(run, "Zeta Quest", "Cart");
        REQUIRE(cart != nullptr);
        CHECK(cart->record.region.text == "eu");
        CHECK(run.learnedIds.size() == 1);
        CHECK(run.learnedIds[0].screenScraperGameId == "12345");
        // The answer is in the shard and the raw store, without credentials and without the account blocks.
        auto shard = fixture.shards->Shard("snes");
        REQUIRE(shard.has_value());
        const ScreenScraperCacheGame* entry = (*shard)->Find("Zeta Quest");
        REQUIRE(entry != nullptr);
        CHECK(entry->found);
        CHECK(entry->systemeId.text == "4");
        CHECK(entry->gameId.text == "12345");
        CHECK(entry->medias.size() == 5);
        const fs::path raw = fixture.cacheRoot / "ScreenScraperCache" / "Raw" / "snes" / "12345.json";
        REQUIRE(fs::exists(raw));
        std::ifstream in(raw, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(text));
    }
}

TEST_CASE("The ScreenScraper answer in the shard is used without any query, whatever its age")
{
    TestScrapeFixture fixture("ScrapeShard");
    fixture.AddGame("Zeta Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    {
        auto shard = fixture.shards->Shard("snes");
        REQUIRE(shard.has_value());
        ScreenScraperCacheGame entry = TestScrapeFixture::ShardEntryWithBox("Zeta Quest", "777", "4");
        entry.lastFetched = QtDateTime{};
        (*shard)->ReplaceEntry(entry);
        REQUIRE((*shard)->Save().has_value());
    }
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(fixture.http.Count("jeuInfos.php") == 0);
    CHECK(fixture.http.Count("mediaJeu.php") == 1);
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 1);
    CHECK(run.learnedIds.size() == 1);
    CHECK(run.learnedIds[0].screenScraperGameId == "777");
}
