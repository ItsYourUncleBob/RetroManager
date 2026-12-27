// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <set>

#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Cache/ScreenScraperShard.h"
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

} // namespace

TEST_CASE("An image another game of the platform already has is copied into this game's folder, not downloaded again")
{
    TestScrapeFixture fixture("ScrapeDedupe");
    fixture.AddGame("Mystic Quest");
    fixture.AddGame("Mystic Quest (USA)");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* first = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    const ScrapeSlotResult* second = TestScrapeFixture::Find(run, "Mystic Quest (USA)", "Box");
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(first->outcome == ScrapeOutcome::Downloaded);
    CHECK(second->outcome == ScrapeOutcome::FromCache);
    CHECK(fixture.http.Total() == 1);
    CHECK(second->record.gameName.text == "Mystic Quest (USA)");
    CHECK(second->record.storageLocation.text == "Mystic Quest (USA)/BoxFront.png");
    CHECK(second->record.sourceUrl.text == first->record.sourceUrl.text);
    CHECK(fs::is_regular_file(fixture.cacheRoot / "snes" / second->record.storageLocation.text));
    CHECK(ReadFile(fixture.cacheRoot / "snes" / second->record.storageLocation.text) == ReadFile(fixture.cacheRoot / "snes" / first->record.storageLocation.text));
    CHECK(fixture.RecordsOnDisk() == 2);
}

TEST_CASE("The CRC of a ScreenScraper image only matches on its own platform")
{
    TestScrapeFixture fixture("ScrapePlatformScope");
    fixture.AddGame("Zeta Quest");
    fixture.AddGame("Zeta Quest", fixture.nes);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 2);
    CHECK(fixture.http.Count("mediaJeu.php") == 2);
    CHECK(fixture.http.Count("jeuInfos.php") == 2);
    // The same game of the same platform under another slot of the same type would match: one slot, so no third request.
    CHECK(fixture.RecordsOnDisk() == 2);
}

TEST_CASE("A cached record whose file is gone is removed and the image is fetched again")
{
    TestScrapeFixture fixture("ScrapeStale");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    const ScrapeRunResult first = fixture.Run(snapshot);
    const ScrapeSlotResult* result = TestScrapeFixture::Find(first, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    const fs::path file = fixture.cacheRoot / "snes" / result->record.storageLocation.text;
    REQUIRE(fs::remove(file));

    const ScrapeRunResult second = fixture.Run(snapshot);
    CHECK(TestScrapeFixture::Count(second, ScrapeOutcome::Downloaded) == 1);
    CHECK(second.counts.staleRecordsRemoved == 1);
    CHECK(fixture.http.Total() == 2);
    CHECK(fs::is_regular_file(file));
    CHECK(fixture.RecordsOnDisk() == 1);
}

TEST_CASE("A record that names a missing file outside the cache is warned about and never removed")
{
    TestScrapeFixture fixture("ScrapeAbsolute");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    {
        MediaCacheStore store(fixture.cacheRoot);
        MediaRecord record;
        record.platform = 21;
        record.gameName = CacheString("Mystic Quest");
        record.SetMediaType(GameImageMediaType::BoxFront);
        record.SetSource(MediaSource::Local);
        record.storageLocation = CacheString("D:/Example/gone/BoxFront.png");
        store.AddRecord(record);
        REQUIRE(store.Save().has_value());
    }
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    CHECK(run.counts.staleRecordsRemoved == 0);
    bool warned = false;
    for (const std::string& note : run.notes)
        if (note.find("D:/Example/gone/BoxFront.png") != std::string::npos)
            warned = true;
    CHECK(warned);
    MediaCacheStore reloaded(fixture.cacheRoot);
    REQUIRE(reloaded.Load().has_value());
    bool kept = false;
    for (const auto& [id, record] : reloaded.Records())
        if (record.storageLocation.text == "D:/Example/gone/BoxFront.png")
            kept = true;
    CHECK(kept);
}

TEST_CASE("Fallback levels: the chain is walked lazily and stops at the first level that gives an image")
{
    SUBCASE("level 0 wins: the fallbacks are never asked")
    {
        TestScrapeFixture fixture("ScrapeChain0");
        fixture.AddGame("Mystic Quest");
        auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        fixture.AddGameFallback(*slot, "Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
        fixture.UseLaunchBox();
        fixture.NoScreenScraper();
        fixture.RouteLaunchBoxImages();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
        REQUIRE(result != nullptr);
        CHECK(result->level == 0);
        CHECK(fixture.http.Total() == 1);
    }
    SUBCASE("another image type of the game at level 1")
    {
        TestScrapeFixture fixture("ScrapeChain1");
        fixture.AddGame("Mystic Quest: Dark Tower");
        auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        fixture.AddGameFallback(*slot, "Back", GameImageMediaType::BoxBack, ImageSource::LaunchBoxOnly);
        fixture.UseLaunchBox();
        fixture.NoScreenScraper();
        fixture.RouteLaunchBoxImages();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest: Dark Tower", "Box");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::Downloaded);
        CHECK(result->level == 1);
        CHECK(result->record.MediaType() == GameImageMediaType::BoxBack);
        CHECK(result->record.storageLocation.text == "Mystic Quest_ Dark Tower/BoxBack.png");
    }
    SUBCASE("a static file at the last level")
    {
        TestScrapeFixture fixture("ScrapeChainStatic");
        fixture.AddGame("Star Raiders");
        auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        const fs::path placeholder = fixture.project.Root() / "Placeholder.png";
        WriteFile(placeholder, PngText(20, 10));
        fixture.AddStaticFallback(*slot, "Placeholder", "Placeholder.png");
        fixture.UseLaunchBox();
        fixture.NoScreenScraper();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Star Raiders", "Box");
        REQUIRE(result != nullptr);
        CHECK(result->outcome == ScrapeOutcome::StaticFile);
        CHECK(result->level == 1);
        CHECK(result->record.Source() == MediaSource::Local);
        CHECK(result->record.MediaType() == GameImageMediaType::BoxFront);
        CHECK(fs::path(result->record.storageLocation.text) == placeholder.generic_string());
        CHECK(result->record.imageWidth == 20);
        CHECK(fixture.http.Total() == 0);
    }
    SUBCASE("the system's own image at a fallback level, asked once for any number of games")
    {
        TestScrapeFixture fixture("ScrapeChainSystem");
        fixture.AddGame("Star Raiders");
        fixture.AddGame("Star Raiders (Europe)");
        auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        fixture.AddSystemFallback(*slot, "System", SystemImageMediaType::SystemPhoto, ImageSource::ScreenScraperOnly);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteScreenScraperAnswers();
        const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::SystemMedia) == 2);
        CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::SystemImage) == 1);
        CHECK(fixture.http.Count("systemesListe.php") == 1);
        CHECK(fixture.http.Count("mediaSysteme.php") == 1);
        for (const ScrapeSlotResult& slotResult : run.slots)
            if (slotResult.outcome == ScrapeOutcome::SystemImage)
            {
                CHECK(slotResult.isSystemSlot);
                CHECK(slotResult.record.isSystemMedia);
                CHECK(slotResult.record.SystemMediaType() == SystemImageMediaType::SystemPhoto);
                CHECK(slotResult.record.storageLocation.text == "_System/SystemPhoto.png");
                CHECK(fs::is_regular_file(fixture.cacheRoot / "snes" / "_System" / "SystemPhoto.png"));
            }
    }
}

TEST_CASE("System images: a scope of its own, the system list is asked once")
{
    TestScrapeFixture fixture("ScrapeSystemImages");
    fixture.AddGame("Zeta Quest");
    fixture.AddSystemSlot("Photo", SystemImageMediaType::SystemPhoto, ImageSource::ScreenScraperOnly);
    fixture.AddSystemSlot("Logo", SystemImageMediaType::SystemLogo, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::SystemImages;
    request.systemId = "snes";
    const ScrapeSnapshot snapshot = fixture.Snapshot(request);
    REQUIRE(snapshot.systems.size() == 1);
    CHECK(snapshot.GameCount() == 0);
    CHECK(snapshot.SlotCount() == 2);
    const ScrapeRunResult run = fixture.Run(snapshot, 4);
    CHECK(fixture.http.Count("systemesListe.php") == 1);
    CHECK(fixture.http.Count("jeuInfos.php") == 0);
    const ScrapeSlotResult* photo = TestScrapeFixture::Find(run, "", "Photo");
    REQUIRE(photo != nullptr);
    CHECK(photo->outcome == ScrapeOutcome::SystemImage);
    CHECK(photo->isSystemSlot);
    CHECK(photo->level == 0);
    // The list has no logo for the system.
    const ScrapeSlotResult* logo = TestScrapeFixture::Find(run, "", "Logo");
    REQUIRE(logo != nullptr);
    CHECK(logo->outcome == ScrapeOutcome::Failed);
    // The second run needs nothing: the photo is in the cache, the logo is looked up in the list that is asked for again once.
    const ScrapeRunResult again = fixture.Run(snapshot);
    CHECK(TestScrapeFixture::Find(again, "", "Photo")->outcome == ScrapeOutcome::SystemImage);
    CHECK(fixture.http.Count("mediaSysteme.php") == 1);
}

TEST_CASE("Pixelcade is not supported yet: the slot is skipped with that reason")
{
    TestScrapeFixture fixture("ScrapePixelcade");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Marquee", GameImageMediaType::Marquee, ImageSource::PixelcadeOnly);
    fixture.UseLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Marquee");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Skipped);
    CHECK(result->failure.find("not supported yet") != std::string::npos);
    CHECK(fixture.http.Total() == 0);
}

TEST_CASE("Dimension search: candidates are measured, ranked and the winner downloaded; the losers are remembered as peeked-only")
{
    TestScrapeFixture fixture("ScrapeDimensions");
    fixture.SetRegionPriority({RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::World});
    fixture.AddGame("Mystic Quest");
    auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    slot->SetPreferredDimensions(Vector2{600.0f, 0.0f});
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.http.Route("a1.png", TestScrapeHttp::Answer(200, PngText(300, 400)));
    fixture.http.Route("a2.png", TestScrapeHttp::Answer(200, PngText(600, 800)));
    fixture.http.Route("a3.jpg", TestScrapeHttp::Answer(200, PngText(1200, 1600)));
    fixture.http.Route("a4.png", TestScrapeHttp::Answer(200, PngText(590, 790)));
    fixture.http.Route("a5.png", TestScrapeHttp::Answer(200, PngText(2000, 3000)));
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    const ScrapeRunResult run = fixture.Run(snapshot);
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->outcome == ScrapeOutcome::Downloaded);
    CHECK(result->record.sourceUrl.text.find("a2.png") != std::string::npos);
    CHECK(result->record.imageWidth == 600);
    CHECK(run.counts.peeks == 5);
    CHECK(fixture.http.CountLimited() == 5);
    CHECK(fixture.http.BiggestLimit() <= 262144);
    CHECK(fixture.http.Total() == 6);

    MediaCacheStore reloaded(fixture.cacheRoot);
    REQUIRE(reloaded.Load().has_value());
    std::size_t peeked = 0;
    std::size_t real = 0;
    for (const auto& [id, record] : reloaded.Records())
    {
        if (record.isPeekedOnly)
        {
            ++peeked;
            CHECK(record.storageLocation.text.empty());
            CHECK(record.imageWidth > 0);
        }
        else
            ++real;
    }
    CHECK(real == 1);
    CHECK(peeked == 4);

    SUBCASE("a second game that resolves to the same images knows their sizes from the cache: no peek")
    {
        fixture.AddGame("Mystic Quest (USA)");
        const ScrapeSnapshot both = fixture.Snapshot();
        const ScrapeRunResult again = fixture.Run(both);
        CHECK(TestScrapeFixture::Find(again, "Mystic Quest", "Box")->outcome == ScrapeOutcome::Seeded);
        const ScrapeSlotResult* copy = TestScrapeFixture::Find(again, "Mystic Quest (USA)", "Box");
        REQUIRE(copy != nullptr);
        CHECK(copy->outcome == ScrapeOutcome::FromCache);
        CHECK(copy->record.sourceUrl.text.find("a2.png") != std::string::npos);
        CHECK(again.counts.peeks == 0);
        CHECK(fixture.http.Total() == 6);
    }
}

TEST_CASE("Cancelling stops promptly, keeps the stores readable and returns what was done")
{
    TestScrapeFixture fixture("ScrapeCancel");
    for (int i = 1; i <= 6; ++i)
        fixture.AddGame("Zeta Quest " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    std::atomic<bool> cancel{false};
    fixture.http.CancelAfter(5, &cancel);
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), 1, &cancel);
    CHECK(run.cancelled);
    CHECK(run.slots.size() == 6);
    // The games share the made-up answer, so the later ones find the image of the first by its CRC (copied, FromCache).
    const std::size_t downloaded = TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) + TestScrapeFixture::Count(run, ScrapeOutcome::FromCache);
    const std::size_t skipped = TestScrapeFixture::Count(run, ScrapeOutcome::Skipped);
    CHECK(downloaded >= 1);
    CHECK(skipped >= 1);
    CHECK(downloaded + skipped + TestScrapeFixture::Count(run, ScrapeOutcome::Failed) == 6);
    CHECK(fixture.http.Total() <= 6);
    // The stores on disk are consistent with the results.
    CHECK(fixture.RecordsOnDisk() == downloaded);
    ScreenScraperCacheStore reloaded(fixture.cacheRoot);
    auto loaded = reloaded.Shard("snes");
    REQUIRE(loaded.has_value());
    CHECK((*loaded)->LoadError() == nullptr);
    CHECK((*loaded)->Size() >= downloaded);
}

TEST_CASE("The run takes the lock on the cache: a second run fails cleanly before any work")
{
    TestScrapeFixture fixture("ScrapeLock");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    {
        auto lock = ScrapeCacheLock::Acquire(fixture.cacheRoot);
        REQUIRE(lock.has_value());
        ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(1));
        const auto run = engine.Run(snapshot, fixture.neverCancel, nullptr);
        REQUIRE_FALSE(run.has_value());
        CHECK_FALSE(run.error().Message().empty());
        CHECK(fixture.http.Total() == 0);
        CHECK_FALSE(fs::exists(fixture.cacheRoot / "snes"));
        CHECK_FALSE(fs::exists(fixture.cacheRoot / "MediaCache.dat"));
    }
    const ScrapeRunResult run = fixture.Run(snapshot);
    CHECK(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 1);
}

TEST_CASE("A MediaCache.dat that cannot be read stops the run and is left byte for byte as it was")
{
    TestScrapeFixture fixture("ScrapeBadCache");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    const std::string garbage = "this is not a media cache";
    WriteFile(fixture.cacheRoot / "MediaCache.dat", garbage);
    ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(1));
    const auto run = engine.Run(fixture.Snapshot(), fixture.neverCancel, nullptr);
    REQUIRE_FALSE(run.has_value());
    CHECK(ReadFile(fixture.cacheRoot / "MediaCache.dat") == garbage);
    CHECK(fixture.http.Total() == 0);
    CHECK_FALSE(fs::exists(fixture.cacheRoot / "snes"));
}

TEST_CASE("A cache folder that does not exist stops the run before any work")
{
    TestScrapeFixture fixture("ScrapeNoCache");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    ScrapeEngineInputs inputs = fixture.Inputs();
    inputs.cacheRoot = fixture.project.Root() / "missing";
    ScrapeEngine engine(inputs, TestScrapeFixture::Options(1));
    const auto run = engine.Run(snapshot, fixture.neverCancel, nullptr);
    CHECK_FALSE(run.has_value());
    CHECK_FALSE(fs::exists(fixture.project.Root() / "missing"));
}
