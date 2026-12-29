// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportManifest.h"
#include "Export/ExportPublishList.h"
#include "Export/ExportPlanBuilder.h"
#include "Export/ExportService.h"
#include "Export/ExportSnapshotBuilder.h"
#include "GDRegistry.h"
#include "Imaging/MediaName.h"
#include "Support/TestExportProject.h"
#include "Support/TestMixFixture.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr Color Red{255, 0, 0, 255};
constexpr Color Blue{0, 0, 255, 255};

// A saved project with scraped games whose pictures are in a fake cache, one folder source that holds the ROMs, and a destination folder.
class MediaProject
{
public:
    explicit MediaProject(const std::string& name) : f(name)
    {
        f.project.AddFolder("main", "files/main", true, true);
        GDItem* destinations = nullptr;
        for (const auto& child : f.project.Document().Root()->Children())
        {
            if (dynamic_cast<Destinations*>(child.get()) != nullptr)
                destinations = child.get();
        }
        REQUIRE(destinations != nullptr);
        auto created = GDRegistry::Instance().Create<Destination>(CreateMode::New);
        created->SetName("Device");
        std::error_code ec;
        fs::create_directories(DestinationRoot(), ec);
        created->SetRootPath(DestinationRoot().generic_string());
        destination = created.get();
        REQUIRE(destinations->AddChild(std::move(created)).has_value());
    }

    fs::path DestinationRoot() const { return f.project.Root() / "dest"; }

    // A game with a ROM in the source ("./<name>.sfc", or the path given).
    RetroGame* Game(const std::string& name, const std::string& romPath = {})
    {
        RetroGame* game = f.AddGame(name);
        const std::string rom = romPath.empty() ? "./" + name + ".sfc" : romPath;
        game->SetRomPath(rom);
        TestImportProject::WriteFile(f.project.FilesRoot() / "main" / "roms" / "snes" / rom.substr(2), "rom of " + name);
        return game;
    }

    ScraperGameMediaConfig* Slot(const std::string& name, GameImageMediaType type, const std::string& tag)
    {
        ScraperGameMediaConfig* slot = f.AddSlot(name, type);
        slot->SetOutputTag(tag);
        return slot;
    }

    ExportRunPlan Plan(ExportMode mode = ExportMode::Everything)
    {
        f.project.Save();
        ExportRequest request;
        request.destination = destination->Id();
        request.mode = mode;
        std::expected<ExportRunPlan, Error> plan = ExportService::Plan(f.project.Document(), request, f.project.Table());
        REQUIRE_MESSAGE(plan.has_value(), (plan ? "" : plan.error().ToString()));
        return std::move(*plan);
    }

    ExportRunResult Export(ExportMode mode = ExportMode::Everything)
    {
        ExportRunPlan plan = Plan(mode);
        return ExportService::Execute(std::move(plan));
    }

    ExportSnapshot Snapshot()
    {
        f.project.Save();
        ExportRequest request;
        request.destination = destination->Id();
        std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(f.project.Document(), request, f.project.Table());
        REQUIRE(snapshot.has_value());
        return std::move(*snapshot);
    }

    std::string Text(const std::string& relative) const { return TestExportProject::ReadText(DestinationRoot() / relative); }
    bool Has(const std::string& relative) const { return TestExportProject::Exists(DestinationRoot() / relative); }
    std::string GameList() const { return Text("roms/snes/gamelist.xml"); }
    ExportManifest Manifest() const
    {
        std::expected<ExportManifest, Error> loaded = ExportManifest::Load(DestinationRoot());
        REQUIRE(loaded.has_value());
        return std::move(*loaded);
    }

    TestMixFixture f;
    Destination* destination = nullptr;
};

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

std::size_t CountProblems(const std::vector<ExportProblem>& problems, ExportProblemKind kind, const std::string& part)
{
    std::size_t count = 0;
    for (const ExportProblem& problem : problems)
    {
        if (problem.kind == kind && Contains(problem.message, part))
            ++count;
    }
    return count;
}

const ExportPublishedMedia* FindPublished(const ExportGameSnapshot& game, const std::string& tag)
{
    for (const ExportPublishedMedia& media : game.published)
    {
        if (media.tag == tag)
            return &media;
    }
    return nullptr;
}

} // namespace

TEST_CASE("the media name is the ROM path below the system folder without its last extension")
{
    CHECK(MediaName::Of("./Game (USA).zip") == "Game (USA)");
    CHECK(MediaName::Of("./sub/Game (USA).zip") == "sub/Game (USA)");
    CHECK(MediaName::Of("/sub\\deeper/game.v1.sfc") == "sub/deeper/game.v1");
    CHECK(MediaName::Of("noext") == "noext");
    CHECK(MediaName::Of("./.hidden") == ".hidden");
    CHECK(MediaName::Of("./sub.d/noext") == "sub.d/noext");
    CHECK(MediaName::Of("").empty());
    CHECK(MediaName::Of("../outside.sfc").empty());
    CHECK(MediaName::IsUsable("sub/Game (USA)"));
    CHECK_FALSE(MediaName::IsUsable(""));
    CHECK_FALSE(MediaName::IsUsable("sub/bad."));
    CHECK_FALSE(MediaName::IsUsable("a//b"));
}

TEST_CASE("a game publishes the slots with an output tag that resolve to a file, fallbacks included")
{
    MediaProject p("MediaPublishList");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    ScraperGameMediaConfig* box = p.f.AddSlot("Box", GameImageMediaType::BoxFront); // no output tag
    ScraperGameMediaConfig* logo = p.Slot("Logo", GameImageMediaType::ClearLogo, "wheel");
    ScraperGameMediaConfig* emptySlot = p.Slot("Screen", GameImageMediaType::Screenshot, "image");
    const fs::path marqueeFile = p.f.GiveGameImage(*quest, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    p.f.GiveGameImage(*quest, *box, GameImageMediaType::BoxFront, 4, 4, Red);
    (void)emptySlot;
    // The logo slot has no scraped node: its fallback is a static file used where it is.
    const fs::path staticFile = TestMixFixture::WritePng(p.f.project.Root() / "static" / "logo.png", 4, 4, Blue);
    auto fixed = GDRegistry::Instance().Create<StaticFileFallback>(CreateMode::New);
    fixed->SetMediaFile(staticFile.generic_string());
    REQUIRE(logo->AddChild(std::move(fixed)).has_value());

    const ExportSnapshot snapshot = p.Snapshot();
    REQUIRE(snapshot.systems.size() == 1);
    const ExportGameSnapshot& game = snapshot.systems[0].games[0];
    CHECK(game.mediaName == "Example Quest");
    REQUIRE(game.published.size() == 2);
    const ExportPublishedMedia* marqueeMedia = FindPublished(game, "marquee");
    REQUIRE(marqueeMedia != nullptr);
    CHECK(marqueeMedia->kind == ExportOriginKind::CacheFile);
    CHECK(marqueeMedia->identity == "snes/Example Quest/Marquee.png");
    CHECK(fs::path(marqueeMedia->file).lexically_normal() == marqueeFile.lexically_normal());
    const ExportPublishedMedia* wheel = FindPublished(game, "wheel");
    REQUIRE(wheel != nullptr);
    CHECK(wheel->kind == ExportOriginKind::PlaceFile);
    CHECK(FindPublished(game, "image") == nullptr);
    CHECK(snapshot.problems.empty());
}

TEST_CASE("nothing is published when the destination takes no media")
{
    MediaProject p("MediaOff");
    RetroGame* quest = p.Game("Example Quest");
    p.f.GiveGameImage(*quest, *p.Slot("Marquee", GameImageMediaType::Marquee, "marquee"), GameImageMediaType::Marquee, 4, 4, Red);
    p.destination->SetExportMedia(false);
    const ExportSnapshot snapshot = p.Snapshot();
    CHECK(snapshot.systems[0].games[0].published.empty());
    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK_FALSE(Contains(p.GameList(), "<marquee>"));
}

TEST_CASE("two configurations with one output tag are a serious problem and the first publishes; a mix configuration counts too")
{
    MediaProject p("MediaDuplicateTag");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* first = p.Slot("First", GameImageMediaType::Marquee, "marquee");
    ScraperGameMediaConfig* second = p.Slot("Second", GameImageMediaType::ClearLogo, "Marquee");
    p.f.GiveGameImage(*quest, *first, GameImageMediaType::Marquee, 4, 4, Red);
    p.f.GiveGameImage(*quest, *second, GameImageMediaType::ClearLogo, 4, 4, Blue);
    MixImage* mix = p.f.AddMix("Marquee Mix", 8, 4);
    ScraperGameMixConfig* mixConfig = p.f.AddMixConfig("Mix Output", "marquee", mix);
    (void)mixConfig;
    ScraperGameMediaConfig* third = p.Slot("Third", GameImageMediaType::Screenshot, "image/x");
    (void)third;

    const ExportSnapshot snapshot = p.Snapshot();
    const ExportGameSnapshot& game = snapshot.systems[0].games[0];
    REQUIRE(game.published.size() == 1);
    CHECK(game.published[0].slot == "First");
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::DuplicateDestination, "same output tag") == 2);
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::InvalidPath, "image/x") == 1);
    const ExportRunPlan plan = p.Plan();
    CHECK(plan.HasFailureProblem() == false);
    bool serious = false;
    for (const ExportProblem& problem : plan.problems)
        serious = serious || problem.kind == ExportProblemKind::DuplicateDestination;
    CHECK(serious);
}

TEST_CASE("two games of a system with one media name: a problem, and the first publishes")
{
    MediaProject p("MediaDuplicateName");
    RetroGame* one = p.Game("Example One", "./sub/Twin.sfc");
    RetroGame* two = p.Game("Example Two", "./sub/Twin.zip");
    RetroGame* other = p.Game("Example Three", "./other/Twin.sfc");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    for (RetroGame* game : {one, two, other})
        p.f.GiveGameImage(*game, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    const ExportSnapshot snapshot = p.Snapshot();
    const std::vector<ExportGameSnapshot>& games = snapshot.systems[0].games;
    REQUIRE(games.size() == 3);
    CHECK(games[0].mediaName == "sub/Twin");
    CHECK(games[0].published.size() == 1);
    CHECK(games[1].published.empty());
    CHECK(games[2].mediaName == "other/Twin");
    CHECK(games[2].published.size() == 1);
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::DuplicateDestination, "media name 'sub/Twin'") == 1);
}

TEST_CASE("a slot whose recorded file is not on disk is not published; one line per game, ten per system")
{
    MediaProject p("MediaMissingFile");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    std::vector<fs::path> files;
    for (int i = 0; i < 12; ++i)
    {
        RetroGame* game = p.Game("Example Game " + std::to_string(i));
        files.push_back(p.f.GiveGameImage(*game, *marquee, GameImageMediaType::Marquee, 4, 4, Red));
    }
    for (const fs::path& file : files)
        fs::remove(file);
    const ExportSnapshot snapshot = p.Snapshot();
    for (const ExportGameSnapshot& game : snapshot.systems[0].games)
        CHECK(game.published.empty());
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::MissingInSource, "is not on disk") == 10);
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::MissingInSource, "2 more") == 1);
}

TEST_CASE("an export copies the published pictures, names them in the game list and replaces the source's medium of the tag")
{
    MediaProject p("MediaEndToEnd");
    RetroGame* quest = p.Game("Example Quest");
    RetroGame* racer = p.Game("Example Racer", "./sub/Racer.sfc");
    // The source has an image and a marquee for the quest; the slot publishes "image" only.
    quest->SetImagePath("./media/images/Quest.png");
    quest->SetMarqueePath("./media/marquees/Quest.png");
    TestImportProject::WriteFile(p.f.project.FilesRoot() / "main/roms/snes/media/images/Quest.png", "source image");
    TestImportProject::WriteFile(p.f.project.FilesRoot() / "main/roms/snes/media/marquees/Quest.png", "source marquee");
    ScraperGameMediaConfig* screen = p.Slot("Screen", GameImageMediaType::Screenshot, "image");
    const fs::path questPicture = p.f.GiveGameImage(*quest, *screen, GameImageMediaType::Screenshot, 4, 4, Red);
    const fs::path racerPicture = p.f.GiveGameImage(*racer, *screen, GameImageMediaType::Screenshot, 6, 6, Blue);

    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(TestExportProject::ReadText(p.DestinationRoot() / "roms/snes/media/image/Example Quest.png") == TestExportProject::ReadText(questPicture));
    CHECK(TestExportProject::ReadText(p.DestinationRoot() / "roms/snes/media/image/sub/Racer.png") == TestExportProject::ReadText(racerPicture));
    // The source's image for the tag is not written; its marquee (a tag nothing publishes) is.
    CHECK_FALSE(p.Has("roms/snes/media/images/Quest.png"));
    CHECK(p.Has("roms/snes/media/marquees/Quest.png"));
    const std::string list = p.GameList();
    CHECK(Contains(list, "<image>./media/image/Example Quest.png</image>"));
    CHECK(Contains(list, "<image>./media/image/sub/Racer.png</image>"));
    CHECK(Contains(list, "<marquee>./media/marquees/Quest.png</marquee>"));
    CHECK_FALSE(Contains(list, "./media/images/Quest.png"));

    // The manifest records the origin: the kind and the path below the cache folder, with the picture's size and time.
    const ExportManifest manifest = p.Manifest();
    const ExportManifestFile* record = manifest.Find("roms/snes/media/image/Example Quest.png");
    REQUIRE(record != nullptr);
    CHECK(record->role == ExportFileRole::Media);
    CHECK(record->origin.kind == ExportOriginKind::CacheFile);
    CHECK(record->origin.identity == "snes/Example Quest/Screen.png");
    CHECK(record->origin.size == fs::file_size(questPicture));
    CHECK(record->game == "Example Quest");
    const std::string text = manifest.ToText();
    CHECK(Contains(text, "\"originKind\": \"cache\""));
    CHECK(Contains(text, "\"originPath\": \"snes/Example Quest/Screen.png\""));

    // A second export changes nothing.
    CHECK(p.Plan().IsEmpty());
}

TEST_CASE("another pick of the same size and time is replaced")
{
    MediaProject p("MediaChangedPick");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    const fs::path first = p.f.GiveGameImage(*quest, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    REQUIRE(p.Export().added >= 2);
    // A second picture of the same size and time, in the cache, and the node now points at it.
    const fs::path second = TestMixFixture::WritePng(p.f.cacheRoot / "snes" / "Example Quest" / "Other.png", 4, 4, Red);
    REQUIRE(fs::file_size(second) == fs::file_size(first));
    const std::int64_t time = ExportFileTimes::Of(first).value();
    REQUIRE(ExportFileTimes::Set(second, time));
    ScraperGame* scraped = p.f.ScrapedOf(*quest);
    for (const auto& child : scraped->Children())
        if (auto* node = dynamic_cast<ScraperGameMedia*>(child.get()))
            node->SetStorageLocation("Example Quest/Other.png");
    const ExportRunPlan plan = p.Plan(ExportMode::Everything);
    REQUIRE(plan.replaced == 1);
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.action == ExportAction::Replace)
            CHECK(item.reason == "another file is published now");
    }
    const ExportRunResult result = p.Export(ExportMode::Everything);
    CHECK(result.replaced == 1);
    CHECK(p.Text("roms/snes/media/marquee/Example Quest.png") == TestExportProject::ReadText(second));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.identity == "snes/Example Quest/Other.png");
    CHECK(p.Plan().IsEmpty());
}

TEST_CASE("a picture that changed in the cache is replaced")
{
    MediaProject p("MediaChangedPicture");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    const fs::path file = p.f.GiveGameImage(*quest, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    p.Export();
    TestMixFixture::WritePng(file, 6, 6, Blue);
    REQUIRE(ExportFileTimes::Set(file, 1600000000));
    CHECK(p.Plan(ExportMode::Everything).replaced == 1);
    CHECK(p.Export().replaced == 1);
    CHECK(p.Text("roms/snes/media/marquee/Example Quest.png") == TestExportProject::ReadText(file));
}

TEST_CASE("a file used where it is is copied, recorded by its absolute path and replaced when another file is used")
{
    MediaProject p("MediaInPlace");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* logo = p.Slot("Logo", GameImageMediaType::ClearLogo, "wheel");
    const fs::path one = TestMixFixture::WritePng(p.f.project.Root() / "static" / "one.png", 4, 4, Red);
    const fs::path two = TestMixFixture::WritePng(p.f.project.Root() / "static" / "two.png", 4, 4, Red);
    REQUIRE(ExportFileTimes::Set(two, ExportFileTimes::Of(one).value()));
    auto fixed = GDRegistry::Instance().Create<StaticFileFallback>(CreateMode::New);
    StaticFileFallback* fallback = fixed.get();
    fallback->SetMediaFile(one.generic_string());
    REQUIRE(logo->AddChild(std::move(fixed)).has_value());
    (void)quest;
    p.Export();
    const ExportManifest manifest = p.Manifest();
    const ExportManifestFile* record = manifest.Find("roms/snes/media/wheel/Example Quest.png");
    REQUIRE(record != nullptr);
    CHECK(record->origin.kind == ExportOriginKind::PlaceFile);
    CHECK(fs::path(record->origin.identity) == one.lexically_normal());
    CHECK(p.Plan().IsEmpty());
    fallback->SetMediaFile(two.generic_string());
    const ExportRunPlan plan = p.Plan(ExportMode::Everything);
    CHECK(plan.replaced == 1);
    p.Export(ExportMode::Everything);
    CHECK(p.Text("roms/snes/media/wheel/Example Quest.png") == TestExportProject::ReadText(two));
}

TEST_CASE("a slot that stops publishing is removed through the manifest and its tag is dropped from the game list")
{
    MediaProject p("MediaStopsPublishing");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    ScraperGameMediaConfig* screen = p.Slot("Screen", GameImageMediaType::Screenshot, "image");
    p.f.GiveGameImage(*quest, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    p.f.GiveGameImage(*quest, *screen, GameImageMediaType::Screenshot, 4, 4, Blue);
    p.Export();
    REQUIRE(Contains(p.GameList(), "<marquee>./media/marquee/Example Quest.png</marquee>"));
    marquee->SetOutputTag("");
    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(result.removed == 1);
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png") == nullptr);
    CHECK_FALSE(Contains(p.GameList(), "<marquee>"));
    CHECK(Contains(p.GameList(), "<image>./media/image/Example Quest.png</image>"));
}

TEST_CASE("a file that vanished from the cache after the project was read is reported and not published")
{
    MediaProject p("MediaVanished");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* marquee = p.Slot("Marquee", GameImageMediaType::Marquee, "marquee");
    const fs::path file = p.f.GiveGameImage(*quest, *marquee, GameImageMediaType::Marquee, 4, 4, Red);
    p.f.project.Save();
    ExportRequest request;
    request.destination = p.destination->Id();
    std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(p.f.project.Document(), request, p.f.project.Table());
    REQUIRE(snapshot.has_value());
    REQUIRE(snapshot->systems[0].games[0].published.size() == 1);
    fs::remove(file);
    const std::expected<ExportRunPlan, Error> plan = ExportPlanBuilder::Build(*snapshot, {}, nullptr);
    REQUIRE(plan.has_value());
    CHECK(plan->added == 1); // the ROM only
    CHECK(CountProblems(plan->problems, ExportProblemKind::MissingInSource, "is gone; not published") == 1);
    for (const ExportGameListWork& work : plan->gameLists)
        CHECK_FALSE(Contains(work.text, "<marquee>"));
}

TEST_CASE("an older manifest without origin kinds loads and its source files behave as before")
{
    const std::string text = R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"application":"RetroManager","files":[
        {"path":"roms/snes/a.sfc","size":3,"time":1700000000,"role":"rom","source":"main","sourceId":"x","share":"/roms/snes/a.sfc","sourceSize":3,"sourceTime":1700000000},
        {"path":"roms/snes/media/marquee/a.png","size":3,"time":1700000000,"role":"media","source":"scrape cache","sourceId":"","share":"","sourceSize":3,"sourceTime":1700000000,"originKind":"cache","originPath":"snes/a/Marquee.png"}]})";
    const std::expected<ExportManifest, Error> manifest = ExportManifest::FromText(text);
    REQUIRE(manifest.has_value());
    const ExportManifestFile* source = manifest->Find("roms/snes/a.sfc");
    REQUIRE(source != nullptr);
    CHECK(source->origin.kind == ExportOriginKind::Source);
    CHECK(source->origin.sharePath == "/roms/snes/a.sfc");
    const ExportManifestFile* cache = manifest->Find("roms/snes/media/marquee/a.png");
    REQUIRE(cache != nullptr);
    CHECK(cache->origin.kind == ExportOriginKind::CacheFile);
    CHECK(cache->origin.identity == "snes/a/Marquee.png");
    // And it writes the same again.
    const std::expected<ExportManifest, Error> again = ExportManifest::FromText(manifest->ToText());
    REQUIRE(again.has_value());
    CHECK(again->ToText() == manifest->ToText());
    // An origin kind this version does not know is not guessed.
    CHECK_FALSE(ExportManifest::FromText(R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"files":[{"path":"a.png","size":1,"time":1,"role":"media","sourceSize":1,"sourceTime":1,"originKind":"made","originPath":"t"}]})").has_value());
}

TEST_CASE("snapshot time for 5,000 games with 6 slots each [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    MediaProject p("MediaSnapshotPerf");
    const GameImageMediaType types[6] = {GameImageMediaType::Marquee, GameImageMediaType::ClearLogo, GameImageMediaType::Screenshot,
                                         GameImageMediaType::BoxFront, GameImageMediaType::BoxBack, GameImageMediaType::FanartBackground};
    const char* tags[6] = {"marquee", "wheel", "image", "boxart", "boxback", "fanart"};
    std::vector<ScraperGameMediaConfig*> slots;
    for (int s = 0; s < 6; ++s)
        slots.push_back(p.Slot(std::string("Slot") + tags[s], types[s], tags[s]));
    const fs::path shared = TestMixFixture::WritePng(p.f.cacheRoot / "snes" / "Shared.png", 4, 4, Red);
    (void)shared;
    for (int i = 0; i < 5000; ++i)
    {
        RetroGame* game = p.f.AddGame("Example Game " + std::to_string(i));
        for (int s = 0; s < 6; ++s)
            p.f.GiveSharedGameImage(*game, *slots[s], types[s], "Shared.png");
    }
    p.f.project.Save();
    ExportRequest request;
    request.destination = p.destination->Id();
    const auto start = std::chrono::steady_clock::now();
    std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(p.f.project.Document(), request, p.f.project.Table());
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    REQUIRE(snapshot.has_value());
    std::size_t published = 0;
    for (const ExportGameSnapshot& game : snapshot->systems[0].games)
        published += game.published.size();
    std::printf("  export snapshot, 5,000 games with 6 slots each (%zu published files): %.3f s\n", published, seconds);
    CHECK(published == 30000);
}

TEST_CASE("a video and a manual slot with an output tag are copied to the media folders, listed in the game list and left alone by the next export")
{
    MediaProject p("MediaVideoManual");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* video = p.Slot("Video", GameImageMediaType::Video, "video");
    ScraperGameMediaConfig* manual = p.Slot("Manual", GameImageMediaType::Manual, "manual");
    const std::string videoBytes = std::string("\0\0\0\x18" "ftypmp42\0\0\0\0", 16) + std::string(5000, 'v');
    const std::string manualBytes = "%PDF-1.4\n" + std::string(3000, 'm');
    p.f.GiveGameFile(*quest, *video, GameImageMediaType::Video, "mp4", videoBytes);
    p.f.GiveGameFile(*quest, *manual, GameImageMediaType::Manual, "pdf", manualBytes);
    const ExportRunPlan plan = p.Plan();
    // The ROM, the two files and the game list.
    CHECK(plan.added == 3);
    // The size to copy counts the real size of the files.
    CHECK(plan.bytesToCopy >= videoBytes.size() + manualBytes.size());
    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(p.Text("roms/snes/media/video/Example Quest.mp4") == videoBytes);
    CHECK(p.Text("roms/snes/media/manual/Example Quest.pdf") == manualBytes);
    CHECK(Contains(p.GameList(), "<video>./media/video/Example Quest.mp4</video>"));
    CHECK(Contains(p.GameList(), "<manual>./media/manual/Example Quest.pdf</manual>"));
    CHECK(p.Manifest().Find("roms/snes/media/video/Example Quest.mp4") != nullptr);
    // Nothing changed: the second plan has nothing to do.
    CHECK(p.Plan().IsEmpty());
}
