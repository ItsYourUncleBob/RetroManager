// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDSetPropertyCommand.h"
#include "Scraper/Cache/CacheDumpCommand.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaCacheVerifier.h"
#include "Scraper/Media/MediaSelection.h"
#include "Scraper/Media/MissingMediaIndex.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Support/TestFolder.h"
#include "Support/TestPng.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

std::string PngText(int width, int height)
{
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

fs::path WritePng(const fs::path& file, int width = 20, int height = 10)
{
    fs::create_directories(file.parent_path());
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file;
}

std::string Serialized(GDDocument& document)
{
    std::string text;
    struct Walker
    {
        static void Run(const GDItem& item, std::string& out)
        {
            for (const auto& child : item.Children())
            {
                out += std::string(child->Name()) + "|" + child->Id().ToString();
                if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
                    out += "|" + media->StorageLocation() + (media->Locked() ? "|L" : "");
                out += "\n";
                Run(*child, out);
            }
        }
    };
    Walker::Run(*document.Root(), text);
    return text;
}

MediaCacheStore LoadCache(const fs::path& root)
{
    MediaCacheStore cache(root);
    REQUIRE(cache.Load().has_value());
    return cache;
}

void ApplyRun(TestScrapeFixture& fixture, const ScrapeRunResult& run, const std::string& text = "Scrape")
{
    const MediaCacheStore cache = LoadCache(fixture.cacheRoot);
    auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache, text);
    REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
}

ScraperGameMedia* NodeOf(TestScrapeFixture& fixture, const RetroGame& game, const MediaFallback& slot)
{
    ScrapedSlotResolver resolver(fixture.project.Document());
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    for (const ResolvedSlot& candidate : resolved.slots)
        if (candidate.config == &slot)
            return const_cast<ScraperGameMedia*>(candidate.gameNode);
    return nullptr;
}

struct SlotRecorder : SignalReceiver
{
    void OnChanged() { ++count; }
    int count = 0;
};

// A project with one dimension-search slot (Box, 600 wide preferred) scraped once.
struct DimensionPipeline
{
    explicit DimensionPipeline(const std::string& name) : fixture(name)
    {
        fixture.SetRegionPriority({RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::World});
        mystic = fixture.AddGame("Mystic Quest");
        slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        slot->SetPreferredDimensions(Vector2{600.0f, 0.0f});
        fixture.UseLaunchBox();
        fixture.NoScreenScraper();
        fixture.http.Route("a1.png", TestScrapeHttp::Answer(200, PngText(300, 400)));
        fixture.http.Route("a2.png", TestScrapeHttp::Answer(200, PngText(600, 800)));
        fixture.http.Route("a3.jpg", TestScrapeHttp::Answer(200, PngText(1200, 1600)));
        fixture.http.Route("a4.png", TestScrapeHttp::Answer(200, PngText(590, 790)));
        fixture.http.Route("a5.png", TestScrapeHttp::Answer(200, PngText(2000, 3000)));
        const ScrapeSnapshot snapshot = fixture.Snapshot();
        ApplyRun(fixture, fixture.Run(snapshot));
    }

    ScrapeRunResult Reevaluate()
    {
        ScrapeScopeRequest request;
        auto snapshot = ReevaluateBestMatches::MakeSnapshot(fixture.project.Document(), fixture.table, request);
        REQUIRE_MESSAGE(snapshot.has_value(), std::string(snapshot ? "" : snapshot.error().Message()));
        lastSlots = snapshot->SlotCount();
        ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(2));
        auto run = engine.RunReevaluate(*snapshot, fixture.neverCancel, nullptr);
        REQUIRE_MESSAGE(run.has_value(), std::string(run ? "" : run.error().Message()));
        return std::move(*run);
    }

    TestScrapeFixture fixture;
    RetroGame* mystic = nullptr;
    ScraperGameMediaConfig* slot = nullptr;
    std::size_t lastSlots = 0;
};

} // namespace

TEST_CASE("Re-evaluate leaves a pick that stays the best untouched: no command is pushed")
{
    DimensionPipeline pipeline("ReevalSame");
    const std::string before = Serialized(pipeline.fixture.project.Document());
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    const std::size_t requests = pipeline.fixture.http.Total();
    const ScrapeRunResult run = pipeline.Reevaluate();
    CHECK(pipeline.lastSlots == 1);
    REQUIRE(run.slots.size() == 1);
    CHECK(run.slots[0].outcome == ScrapeOutcome::Unchanged);
    CHECK(run.counts.unchanged == 1);
    CHECK(pipeline.fixture.http.Total() == requests);
    auto applied = ReevaluateBestMatches::Apply(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), run, LoadCache(pipeline.fixture.cacheRoot));
    REQUIRE(applied.has_value());
    CHECK_FALSE(applied->changed);
    CHECK(pipeline.fixture.project.Stack().Count() == stack);
    CHECK(Serialized(pipeline.fixture.project.Document()) == before);
}

TEST_CASE("Re-evaluate replaces a node when another candidate now ranks first, in one undo step")
{
    DimensionPipeline pipeline("ReevalChange");
    ScraperGameMedia* node = NodeOf(pipeline.fixture, *pipeline.mystic, *pipeline.slot);
    REQUIRE(node != nullptr);
    CHECK(node->SourceUrl().find("a2.png") != std::string::npos);
    pipeline.slot->SetPreferredDimensions(Vector2{1200.0f, 0.0f});
    const std::string before = Serialized(pipeline.fixture.project.Document());
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    const ScrapeRunResult run = pipeline.Reevaluate();
    REQUIRE(run.slots.size() == 1);
    CHECK(run.slots[0].outcome != ScrapeOutcome::Unchanged);
    auto applied = ReevaluateBestMatches::Apply(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), run, LoadCache(pipeline.fixture.cacheRoot));
    REQUIRE(applied.has_value());
    CHECK(applied->changed);
    CHECK(pipeline.fixture.project.Stack().Count() == stack + 1);
    CHECK(pipeline.fixture.project.Stack().UndoText().find("Re-evaluate") != std::string::npos);
    ScraperGameMedia* after = NodeOf(pipeline.fixture, *pipeline.mystic, *pipeline.slot);
    REQUIRE(after != nullptr);
    CHECK(after->SourceUrl().find("a3.jpg") != std::string::npos);
    pipeline.fixture.project.Stack().Undo();
    CHECK(Serialized(pipeline.fixture.project.Document()) == before);
}

TEST_CASE("Re-evaluate skips a locked node and a slot with a preferred pin")
{
    DimensionPipeline pipeline("ReevalSkips");
    pipeline.slot->SetPreferredDimensions(Vector2{1200.0f, 0.0f});
    SUBCASE("locked")
    {
        ScraperGameMedia* node = NodeOf(pipeline.fixture, *pipeline.mystic, *pipeline.slot);
        REQUIRE(node != nullptr);
        auto locked = MediaSelection::SetLocked(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), *node, true);
        REQUIRE(locked.has_value());
        const ScrapeRunResult run = pipeline.Reevaluate();
        CHECK(pipeline.lastSlots == 0);
        CHECK(run.slots.empty());
    }
    SUBCASE("pinned")
    {
        const MediaCacheStore cache = LoadCache(pipeline.fixture.cacheRoot);
        const MediaRecord* real = nullptr;
        for (const auto& [id, record] : cache.Records())
            if (!record.isPeekedOnly)
                real = &record;
        REQUIRE(real != nullptr);
        REQUIRE(MediaSelection::MakePreferred(pipeline.fixture.cacheRoot, *real, static_cast<std::int32_t>(GameImageMediaType::BoxFront)).has_value());
        const std::string before = Serialized(pipeline.fixture.project.Document());
        const ScrapeRunResult run = pipeline.Reevaluate();
        REQUIRE(run.slots.size() == 1);
        CHECK(run.slots[0].outcome == ScrapeOutcome::Unchanged);
        ApplyRun(pipeline.fixture, run, "Re-evaluate Best Matches");
        CHECK(Serialized(pipeline.fixture.project.Document()) == before);
    }
}

TEST_CASE("Re-evaluate retries the primary type of a slot that a fallback filled")
{
    TestScrapeFixture fixture("ReevalFallback");
    RetroGame* mystic = fixture.AddGame("Mystic Quest");
    // The made-up LaunchBox data has no Box - Back: the slot is filled by its fallback (a logo).
    auto* slot = fixture.AddSlot("Back", GameImageMediaType::BoxBack, ImageSource::LaunchBoxOnly);
    fixture.AddGameFallback(*slot, "Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    ApplyRun(fixture, fixture.Run(fixture.Snapshot()));
    ScraperGameMedia* node = NodeOf(fixture, *mystic, *slot);
    REQUIRE(node != nullptr);
    CHECK(node->MediaType() == GameImageMediaType::ClearLogo);

    // The primary still has nothing: the node is left alone.
    ScrapeScopeRequest request;
    auto snapshot = ReevaluateBestMatches::MakeSnapshot(fixture.project.Document(), fixture.table, request);
    REQUIRE(snapshot.has_value());
    CHECK(snapshot->SlotCount() == 1);
    ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(1));
    auto run = engine.RunReevaluate(*snapshot, fixture.neverCancel, nullptr);
    REQUIRE(run.has_value());
    REQUIRE(run->slots.size() == 1);
    CHECK(run->slots[0].outcome == ScrapeOutcome::Unchanged);

    // The slot's primary type now has an image: the logo is replaced.
    slot->SetMediaType(GameImageMediaType::BoxFront);
    auto again = ReevaluateBestMatches::MakeSnapshot(fixture.project.Document(), fixture.table, request);
    REQUIRE(again.has_value());
    auto second = engine.RunReevaluate(*again, fixture.neverCancel, nullptr);
    REQUIRE(second.has_value());
    REQUIRE(second->slots.size() == 1);
    CHECK(second->slots[0].outcome != ScrapeOutcome::Unchanged);
    CHECK(second->slots[0].outcome != ScrapeOutcome::Failed);
    auto applied = ReevaluateBestMatches::Apply(fixture.project.Document(), fixture.project.Stack(), *second, LoadCache(fixture.cacheRoot));
    REQUIRE(applied.has_value());
    CHECK(applied->changed);
    ScraperGameMedia* replaced = NodeOf(fixture, *mystic, *slot);
    REQUIRE(replaced != nullptr);
    CHECK(replaced->MediaType() == GameImageMediaType::BoxFront);
}

TEST_CASE("Verify Media Cache removes records whose file is missing, never a file, and keeps peeked and in-place records")
{
    DimensionPipeline pipeline("VerifyCache");
    const fs::path root = pipeline.fixture.cacheRoot;
    TestFolder outside("VerifyOutside");
    const fs::path local = WritePng(outside.Path() / "mine.png");
    const fs::path missingLocal = outside.Path() / "gone.png";
    {
        MediaCacheStore store(root);
        REQUIRE(store.Load().has_value());
        const MediaCacheStore snapshot = LoadCache(root);
        MediaRecord base;
        for (const auto& [id, record] : snapshot.Records())
            if (!record.isPeekedOnly)
                base = record;
        REQUIRE(base.id != 0);
        MediaRecord gone = base;
        gone.id = 0;
        gone.sourceUrl = CacheString("https://example.invalid/gone.png");
        gone.crc = CacheString("0000AAAA");
        gone.storageLocation = CacheString("Mystic Quest/Vanished.png");
        store.AddRecord(gone);
        MediaRecord inPlace = base;
        inPlace.id = 0;
        inPlace.sourceUrl = CacheString();
        inPlace.crc = CacheString();
        inPlace.storageLocation = CacheString(local.generic_string());
        store.AddRecord(inPlace);
        inPlace.storageLocation = CacheString(missingLocal.generic_string());
        store.AddRecord(inPlace);
        REQUIRE(store.Save().has_value());
    }
    std::size_t filesBefore = 0;
    for (const auto& entry : fs::recursive_directory_iterator(root))
        filesBefore += entry.is_regular_file() ? 1 : 0;
    const std::size_t recordsBefore = LoadCache(root).Records().size();

    std::atomic<bool> cancelled{true};
    auto cancelledRun = MediaCacheVerifier::Verify(root, pipeline.fixture.table, cancelled);
    REQUIRE(cancelledRun.has_value());
    CHECK(cancelledRun->cancelled);
    CHECK(cancelledRun->removed == 0);
    CHECK(LoadCache(root).Records().size() == recordsBefore);

    std::atomic<bool> go{false};
    auto result = MediaCacheVerifier::Verify(root, pipeline.fixture.table, go);
    REQUIRE_MESSAGE(result.has_value(), std::string(result ? "" : result.error().Message()));
    CHECK_FALSE(result->cancelled);
    CHECK(result->removed == 1);
    CHECK(result->checked == recordsBefore);
    CHECK(result->keptPeeked == 4);
    CHECK(result->keptInPlaceMissing == 1);
    REQUIRE(result->systems.contains("snes"));
    CHECK(result->systems["snes"].removed == 1);
    CHECK(LoadCache(root).Records().size() == recordsBefore - 1);
    std::size_t filesAfter = 0;
    for (const auto& entry : fs::recursive_directory_iterator(root))
        filesAfter += entry.is_regular_file() ? 1 : 0;
    CHECK(filesAfter == filesBefore);
    CHECK(fs::exists(local));

    // The project is not changed by the check; a node whose file is gone is reported.
    const std::string before = Serialized(pipeline.fixture.project.Document());
    CHECK(MediaCacheVerifier::FindNodesWithMissingFiles(pipeline.fixture.project.Document()).empty());
    ScraperGameMedia* node = NodeOf(pipeline.fixture, *pipeline.mystic, *pipeline.slot);
    REQUIRE(node != nullptr);
    std::error_code ec;
    fs::remove(ScrapeCachePaths::ResolveStorageLocation(root, "snes", node->StorageLocation()), ec);
    const std::vector<MissingNode> missing = MediaCacheVerifier::FindNodesWithMissingFiles(pipeline.fixture.project.Document());
    REQUIRE(missing.size() == 1);
    CHECK(missing[0].nodeId == node->Id());
    CHECK(Serialized(pipeline.fixture.project.Document()) == before);
}

TEST_CASE("Preferred pins survive a reload and a CacheDump verify round trip")
{
    DimensionPipeline pipeline("PinRoundTrip");
    const MediaCacheStore cache = LoadCache(pipeline.fixture.cacheRoot);
    const MediaRecord* real = nullptr;
    for (const auto& [id, record] : cache.Records())
        if (!record.isPeekedOnly)
            real = &record;
    REQUIRE(real != nullptr);
    const auto type = static_cast<std::int32_t>(GameImageMediaType::BoxFront);
    REQUIRE(MediaSelection::MakePreferred(pipeline.fixture.cacheRoot, *real, type).has_value());
    const MediaCacheStore reloaded = LoadCache(pipeline.fixture.cacheRoot);
    bool pinned = false;
    for (const auto& [id, record] : reloaded.Records())
        pinned = pinned || record.IsPreferredFor(type);
    CHECK(pinned);
    std::ostringstream out;
    std::ostringstream err;
    const std::vector<std::string> arguments{pipeline.fixture.cacheRoot.string(), "verify"};
    CHECK(CacheDumpCommand::Run(arguments, nullptr, out, err) == 0);
}

TEST_CASE("A refresh asks again about entries older than the days, and keeps the old entry when the refresh fails")
{
    TestScrapeFixture fixture("FillRefresh");
    for (int i = 1; i <= 4; ++i)
        fixture.AddGame("Game " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteScreenScraperAnswers();
    auto built = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::CacheFill);
    REQUIRE(built.has_value());
    const auto fill = [&](bool refresh, int days) {
        ScreenScraperCacheFillOptions options;
        options.refreshOlder = refresh;
        options.refreshDays = days;
        options.engine = TestScrapeFixture::Options(1);
        ScreenScraperCacheFillInputs inputs;
        inputs.screenScraper = fixture.screenScraper.get();
        inputs.throttle = &fixture.throttle;
        inputs.screenScraperMaxThreads = 4;
        inputs.screenScraperCache = fixture.shards.get();
        inputs.cacheRoot = fixture.cacheRoot;
        ScreenScraperCacheFill filler(inputs, options);
        auto result = filler.Run(*built, fixture.neverCancel, nullptr);
        REQUIRE_MESSAGE(result.has_value(), std::string(result ? "" : result.error().Message()));
        return std::move(*result);
    };
    const ScreenScraperCacheFillResult first = fill(false, 0);
    REQUIRE(first.counts.done == 4);

    // Age two entries by a year; the other two stay fresh.
    {
        ScreenScraperCacheStore store(fixture.cacheRoot);
        auto shard = store.Shard("snes");
        REQUIRE(shard.has_value());
        std::vector<ScreenScraperCacheGame> entries = (*shard)->Entries();
        int aged = 0;
        for (ScreenScraperCacheGame& entry : entries)
        {
            if (aged++ >= 2)
                break;
            entry.lastFetched.julianDay -= 365;
            (*shard)->ReplaceEntry(entry);
        }
        REQUIRE(store.SaveDirtyShards().has_value());
    }
    fixture.shards = std::make_unique<ScreenScraperCacheStore>(fixture.cacheRoot);

    SUBCASE("without refresh nothing is asked")
    {
        const ScreenScraperCacheFillResult second = fill(false, 30);
        CHECK(second.counts.toFetch == 0);
        CHECK(second.counts.alreadyKnown == 4);
    }
    SUBCASE("with refresh the two old entries are asked again and become fresh")
    {
        const std::size_t before = fixture.http.Count("jeuInfos.php");
        const ScreenScraperCacheFillResult second = fill(true, 30);
        CHECK(second.counts.toFetch == 2);
        CHECK(second.counts.alreadyKnown == 2);
        CHECK(fixture.http.Count("jeuInfos.php") == before + 2);
        const ScreenScraperCacheFillResult third = fill(true, 30);
        CHECK(third.counts.toFetch == 0);
    }
    SUBCASE("a failed refresh keeps the old entry")
    {
        fixture.http.Route("jeuInfos.php", TestScrapeHttp::Answer(500, "Erreur"));
        std::vector<ScreenScraperCacheGame> oldEntries;
        {
            ScreenScraperCacheStore store(fixture.cacheRoot);
            oldEntries = (*store.Shard("snes"))->Entries();
        }
        const ScreenScraperCacheFillResult second = fill(true, 30);
        CHECK(second.counts.failed == 2);
        ScreenScraperCacheStore store(fixture.cacheRoot);
        const std::vector<ScreenScraperCacheGame> now = (*store.Shard("snes"))->Entries();
        REQUIRE(now.size() == oldEntries.size());
        for (std::size_t i = 0; i < now.size(); ++i)
        {
            CHECK(now[i].found == oldEntries[i].found);
            CHECK(now[i].lastFetched.julianDay == oldEntries[i].lastFetched.julianDay);
            CHECK(now[i].medias.size() == oldEntries[i].medias.size());
        }
    }
}

TEST_CASE("The missing-media index counts the worst priority per game and bubbles it to the system")
{
    TestScrapeFixture fixture("MissingIndex");
    RetroGame* mystic = fixture.AddGame("Mystic Quest");
    RetroGame* excluded = fixture.AddGame("Zeta Quest", nullptr, false);
    auto* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    auto* logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
    box->SetPriority(MediaPriority::Medium);
    logo->SetPriority(MediaPriority::Low);
    fixture.UseLaunchBox();
    fixture.UseScreenScraper();
    fixture.RouteLaunchBoxImages();
    fixture.RouteScreenScraperAnswers();

    MissingMediaIndex index(fixture.project.Document(), &fixture.project.Stack());
    SlotRecorder recorder;
    Connection connection = index.Changed.Connect(&recorder, &SlotRecorder::OnChanged);
    REQUIRE(index.Game(*mystic).has_value());
    CHECK(*index.Game(*mystic) == MediaPriority::Medium);
    REQUIRE(index.System(*fixture.snes).has_value());
    CHECK(*index.System(*fixture.snes) == MediaPriority::Medium);
    // An excluded game counts for nothing.
    CHECK_FALSE(index.Game(*excluded).has_value());

    const auto computed = index.GetStats().gamesComputed;
    (void)index.Game(*mystic);
    (void)index.System(*fixture.snes);
    CHECK(index.GetStats().gamesComputed == computed);

    // A scrape fills both slots: the index follows the apply without a rescan.
    const int notified = recorder.count;
    ApplyRun(fixture, fixture.Run(fixture.Snapshot(), 2));
    CHECK(recorder.count > notified);
    CHECK_FALSE(index.Game(*mystic).has_value());
    CHECK_FALSE(index.System(*fixture.snes).has_value());

    // Undo brings the badge back; redo takes it away.
    fixture.project.Stack().Undo();
    REQUIRE(index.Game(*mystic).has_value());
    CHECK(*index.Game(*mystic) == MediaPriority::Medium);
    fixture.project.Stack().Redo();
    CHECK_FALSE(index.Game(*mystic).has_value());

    // A node whose file is missing on disk counts as missing, after a Rebuild (files are looked at once).
    ScraperGameMedia* node = NodeOf(fixture, *mystic, *box);
    REQUIRE(node != nullptr);
    std::error_code ec;
    fs::remove(ScrapeCachePaths::ResolveStorageLocation(fixture.cacheRoot, "snes", node->StorageLocation()), ec);
    CHECK_FALSE(index.Game(*mystic).has_value());
    index.Rebuild();
    REQUIRE(index.Game(*mystic).has_value());
    CHECK(*index.Game(*mystic) == MediaPriority::Medium);
}

TEST_CASE("The index follows a game's inclusion and a locked selection")
{
    TestScrapeFixture fixture("MissingIndexInclude");
    RetroGame* mystic = fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    MissingMediaIndex index(fixture.project.Document(), &fixture.project.Stack());
    REQUIRE(index.Game(*mystic).has_value());
    REQUIRE(index.System(*fixture.snes).has_value());
    auto command = GDSetPropertyCommand::Create(*mystic, "IsIncluded", Value::From(false));
    REQUIRE(command.has_value());
    fixture.project.Stack().Execute(std::move(*command));
    CHECK_FALSE(index.Game(*mystic).has_value());
    CHECK_FALSE(index.System(*fixture.snes).has_value());
    fixture.project.Stack().Undo();
    CHECK(index.Game(*mystic).has_value());
    CHECK(index.System(*fixture.snes).has_value());
}

TEST_CASE("A local image is used in place, rejected when missing, not an image, or inside the cache's own data")
{
    TestScrapeFixture fixture("LocalUse");
    RetroGame* mystic = fixture.AddGame("Mystic Quest");
    auto* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    TestFolder folder("LocalUseFiles");
    const fs::path png = WritePng(folder.Path() / "front.png", 20, 10);
    const fs::path text = folder.Path() / "notes.txt";
    {
        std::ofstream out(text, std::ios::binary);
        out << "not a picture";
    }
    GDDocument& document = fixture.project.Document();
    GDCommandStack& stack = fixture.project.Stack();
    const std::string before = Serialized(document);

    CHECK_FALSE(LocalMedia::UseForGameSlot(document, stack, fixture.table, *mystic, box->Id(), folder.Path() / "nope.png", false).has_value());
    CHECK_FALSE(LocalMedia::UseForGameSlot(document, stack, fixture.table, *mystic, box->Id(), text, false).has_value());
    const fs::path insideCache = WritePng(fixture.cacheRoot / "LaunchBox" / "inside.png");
    CHECK_FALSE(LocalMedia::UseForGameSlot(document, stack, fixture.table, *mystic, box->Id(), insideCache, false).has_value());
    const fs::path insideShards = WritePng(fixture.cacheRoot / "ScreenScraperCache" / "inside.png");
    CHECK_FALSE(LocalMedia::UseForGameSlot(document, stack, fixture.table, *mystic, box->Id(), insideShards, false).has_value());
    CHECK(Serialized(document) == before);

    const std::size_t steps = stack.Count();
    auto used = LocalMedia::UseForGameSlot(document, stack, fixture.table, *mystic, box->Id(), png, true);
    REQUIRE_MESSAGE(used.has_value(), std::string(used ? "" : used.error().Message()));
    CHECK(used->nodeCreated);
    CHECK(used->pinned);
    CHECK(stack.Count() == steps + 1);
    ScraperGameMedia* node = NodeOf(fixture, *mystic, *box);
    REQUIRE(node != nullptr);
    CHECK(node->Source() == MediaSource::Local);
    CHECK(node->Locked());
    CHECK(node->SourceUrl().empty());
    CHECK(node->Crc().empty());
    CHECK(node->Region().empty());
    CHECK(fs::path(node->StorageLocation()) == png.lexically_normal());
    CHECK(fs::exists(png));
    // The cache holds a record of source Local for the file, pinned.
    const MediaCacheStore cache = LoadCache(fixture.cacheRoot);
    const MediaRecord* local = nullptr;
    for (const auto& [id, record] : cache.Records())
        if (record.Source() == MediaSource::Local)
            local = &record;
    REQUIRE(local != nullptr);
    CHECK(local->imageWidth == 20);
    CHECK(local->imageHeight == 10);
    CHECK(local->IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront)));
    stack.Undo();
    CHECK(Serialized(document) == before);
}

TEST_CASE("Add local media attaches a node to the one slot that has the type, never to a mix or a guess")
{
    TestScrapeFixture fixture("LocalAdd");
    RetroGame* mystic = fixture.AddGame("Mystic Quest");
    auto* shot = fixture.AddSlot("Shot", GameImageMediaType::Screenshot, ImageSource::LaunchBoxFirst);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.AddSlot("Box 2", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.NoLaunchBox();
    fixture.NoScreenScraper();
    TestFolder folder("LocalAddFiles");
    const fs::path png = WritePng(folder.Path() / "pic.png");
    GDDocument& document = fixture.project.Document();
    GDCommandStack& stack = fixture.project.Stack();

    const std::vector<GameImageMediaType> missing = LocalMedia::MissingGameTypes(*mystic);
    CHECK(std::find(missing.begin(), missing.end(), GameImageMediaType::Screenshot) != missing.end());
    CHECK(LocalMedia::OwningSlotFor(document, *mystic, GameImageMediaType::Screenshot) == shot->Id());
    CHECK(LocalMedia::OwningSlotFor(document, *mystic, GameImageMediaType::BoxFront).IsNull());
    CHECK(LocalMedia::OwningSlotFor(document, *mystic, GameImageMediaType::BoxBack).IsNull());

    auto owned = LocalMedia::AddGameMedia(document, stack, fixture.table, *mystic, GameImageMediaType::Screenshot, png, false);
    REQUIRE_MESSAGE(owned.has_value(), std::string(owned ? "" : owned.error().Message()));
    ScraperGameMedia* ownedNode = NodeOf(fixture, *mystic, *shot);
    REQUIRE(ownedNode != nullptr);
    CHECK(ownedNode->MediaType() == GameImageMediaType::Screenshot);
    // The type is no longer missing.
    const std::vector<GameImageMediaType> after = LocalMedia::MissingGameTypes(*mystic);
    CHECK(std::find(after.begin(), after.end(), GameImageMediaType::Screenshot) == after.end());

    auto orphan = LocalMedia::AddGameMedia(document, stack, fixture.table, *mystic, GameImageMediaType::BoxFront, png, false);
    REQUIRE_MESSAGE(orphan.has_value(), std::string(orphan ? "" : orphan.error().Message()));
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(*mystic, true);
    REQUIRE(resolved.orphans.size() == 1);
    CHECK(resolved.orphans[0].gameNode->MediaType() == GameImageMediaType::BoxFront);
    // A second add of a type the game has is refused.
    CHECK_FALSE(LocalMedia::AddGameMedia(document, stack, fixture.table, *mystic, GameImageMediaType::BoxFront, png, false).has_value());
}

TEST_CASE("The alternative counts tell without a network whether a slot may have several pictures")
{
    DimensionPipeline pipeline("CountsAlt");
    const MediaCacheStore cache = LoadCache(pipeline.fixture.cacheRoot);
    ScrapedSlotResolver resolver(pipeline.fixture.project.Document());
    const ResolvedSlots resolved = resolver.ResolveGame(*pipeline.mystic, true);
    REQUIRE(resolved.slots.size() == 1);
    AlternativeCounts counts(pipeline.fixture.table, &cache, nullptr, pipeline.fixture.launchBox.get());
    const std::size_t requests = pipeline.fixture.http.Total();
    const AlternativeAvailability availability = counts.ForGameSlot(*pipeline.mystic, resolved, resolved.slots[0]);
    CHECK(availability.launchBox);
    CHECK(availability.any);
    CHECK(pipeline.fixture.http.Total() == requests);
    AlternativeCounts none(pipeline.fixture.table, nullptr, nullptr, nullptr);
    CHECK_FALSE(none.ForGameSlot(*pipeline.mystic, resolved, resolved.slots[0]).any);
}

TEST_CASE("The alternatives rule: a picture other than the shown one, from any source, and never the node's stored flag")
{
    DimensionPipeline pipeline("CountsRule");
    const MediaCacheStore cache = LoadCache(pipeline.fixture.cacheRoot);
    ScrapedSlotResolver resolver(pipeline.fixture.project.Document());
    const ResolvedSlots resolved = resolver.ResolveGame(*pipeline.mystic, true);
    REQUIRE(resolved.slots.size() == 1);
    ResolvedSlot slot = resolved.slots[0];
    const RetroSystemInfo* info = pipeline.fixture.table.Find(resolved.systemId);
    REQUIRE(info != nullptr);
    // The records the dialog could list (a file, not peeked only), and those of them that are not the shown picture's own.
    std::size_t pictures = 0;
    std::size_t others = 0;
    for (const GameImageMediaType type : slot.gameTypes)
        for (const MediaRecord* record : cache.RecordsForGameAndType(info->cacheId, resolved.cacheName, static_cast<std::int32_t>(type)))
            if (!record->isPeekedOnly && !record->storageLocation.text.empty())
            {
                ++pictures;
                if (record->storageLocation.text != slot.storageLocation)
                    ++others;
            }

    // The cache alone: the picture the slot shows is the current one, so the cache offers an alternative only when it holds another.
    AlternativeCounts cacheOnly(pipeline.fixture.table, &cache, nullptr, nullptr);
    CHECK(cacheOnly.ForGameSlot(*pipeline.mystic, resolved, slot).any == (others > 0));
    CHECK(cacheOnly.ForGameSlot(*pipeline.mystic, resolved, slot).cache == (others > 0));

    // A stored flag that says true (a stale one, or a legacy import's) does not light the icon by itself; one that says false does not hide it.
    ResolvedSlot flagged = slot;
    flagged.hasAlternativesFlag = true;
    const AlternativeAvailability stale = cacheOnly.ForGameSlot(*pipeline.mystic, resolved, flagged);
    CHECK(stale.nodeFlag);
    CHECK(stale.any == (others > 0));
    ResolvedSlot unflagged = slot;
    unflagged.hasAlternativesFlag = false;
    AlternativeCounts withBox(pipeline.fixture.table, &cache, nullptr, pipeline.fixture.launchBox.get());
    CHECK(withBox.ForGameSlot(*pipeline.mystic, resolved, unflagged).any);

    // A slot that shows nothing of its own offers everything the sources have: one cached picture is already an alternative.
    ResolvedSlot empty = slot;
    empty.via = ResolvedSlot::Via::None;
    empty.resolved = false;
    empty.gameNode = nullptr;
    CHECK(cacheOnly.ForGameSlot(*pipeline.mystic, resolved, empty).any == (pictures > 0));
}

