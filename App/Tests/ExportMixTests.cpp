// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Export/ExportComposedMedia.h"
#include "Export/ExportExecutor.h"
#include "Export/ExportManifest.h"
#include "Export/ExportPlanBuilder.h"
#include "Export/ExportService.h"
#include "Export/ExportSnapshotBuilder.h"
#include "Export/StagedFile.h"
#include "GDImage.h"
#include "GDMainThreadQueue.h"
#include "GDRegistry.h"
#include "GDWorkerPool.h"
#include "Imaging/MixTag.h"
#include "Signals.h"
#include "Support/TestExportProject.h"
#include "Support/TestMainThread.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr Color Red{255, 0, 0, 255};
constexpr Color Blue{0, 0, 255, 255};

// A saved project with one folder source that holds the ROMs, a destination folder, and a marquee mix of 32 x 8 (one stretched layer with the
// "Logo Source" picture of the game) published as "marquee" by the configuration "Marquee".
class MixProject
{
public:
    explicit MixProject(const std::string& name) : f(name)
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

        source = f.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        mix = f.AddMix("Marquee Mix", 32, 8);
        logo = f.AddLayer(*mix, "Logo", source);
        TestValues::SetEnum(*logo->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*logo->Transform(), "FitSize", 32.0f, 8.0f);
        config = f.AddMixConfig("Marquee", "marquee", mix);
    }

    fs::path DestinationRoot() const { return f.project.Root() / "dest"; }

    // A game with a ROM in the source; with a logo (a picture the mix draws) unless `withLogo` is false (then no layout of the mix is complete).
    RetroGame* Game(const std::string& name, const std::string& romPath = {}, bool withLogo = true, Color colour = Red)
    {
        RetroGame* game = f.AddGame(name);
        const std::string rom = romPath.empty() ? "./" + name + ".sfc" : romPath;
        game->SetRomPath(rom);
        TestImportProject::WriteFile(f.project.FilesRoot() / "main" / "roms" / "snes" / rom.substr(2), "rom of " + name);
        if (withLogo)
            f.GiveGameImage(*game, *source, GameImageMediaType::ClearLogo, 8, 4, colour);
        return game;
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

    ExportRunResult Export(ExportMode mode = ExportMode::Everything, const ExportOptions& options = {})
    {
        ExportRunPlan plan = Plan(mode);
        return ExportService::Execute(std::move(plan), options);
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

    // The picture the destination holds, decoded.
    std::shared_ptr<GDImage> Picture(const std::string& relative) const
    {
        std::expected<std::shared_ptr<GDImage>, Error> image = GDImage::DecodeFile(DestinationRoot() / relative);
        REQUIRE_MESSAGE(image.has_value(), (image ? "" : image.error().ToString()));
        return *image;
    }

    TestMixFixture f;
    Destination* destination = nullptr;
    MixGameMediaSource* source = nullptr;
    MixImage* mix = nullptr;
    MixLayer* logo = nullptr;
    ScraperGameMixConfig* config = nullptr;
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

const ExportRunPlanItem* FindItem(const ExportRunPlan& plan, const std::string& path)
{
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.path == path)
            return &item;
    }
    return nullptr;
}

bool HasPartFiles(const fs::path& root)
{
    for (const auto& entry : fs::recursive_directory_iterator(root))
    {
        if (entry.is_regular_file() && StagedFile::IsTemporaryName(entry.path().filename()))
            return true;
    }
    return false;
}

class FinishedFlag : public SignalReceiver
{
public:
    void OnFinished(const ExportRunResult&) { done = true; }
    bool done = false;
};

// Watches the progress: the bytes done never pass the total; cancels after some files when asked to.
class ProgressWatcher : public SignalReceiver
{
public:
    ProgressWatcher(ExportExecutor& executor, std::size_t cancelAfter) : m_executor(executor), m_cancelAfter(cancelAfter) {}
    void OnProgress(const ExportProgress& progress)
    {
        if (progress.bytesDone > progress.bytesTotal)
            over = true;
        last = progress;
        if (m_cancelAfter != 0 && progress.phase == ExportProgress::Phase::Copying && progress.filesDone >= m_cancelAfter && !m_cancelled)
        {
            m_cancelled = true;
            m_executor.Cancel();
        }
    }
    bool over = false;
    ExportProgress last;

private:
    ExportExecutor& m_executor;
    std::size_t m_cancelAfter;
    bool m_cancelled = false;
};

} // namespace

TEST_CASE("a mix with an output tag is published with its tag and the game's media name, a game in a subfolder too")
{
    MixProject p("ExportMixPublish");
    p.Game("Example Quest");
    p.Game("Example Racer", "./sub/Racer.sfc");
    const ExportSnapshot snapshot = p.Snapshot();
    REQUIRE(snapshot.systems.size() == 1);
    const std::vector<ExportGameSnapshot>& games = snapshot.systems[0].games;
    REQUIRE(games.size() == 2);
    CHECK(games[0].mediaName == "Example Quest");
    CHECK(games[1].mediaName == "sub/Racer");
    for (const ExportGameSnapshot& game : games)
    {
        REQUIRE(game.published.size() == 1);
        const ExportPublishedMedia& media = game.published[0];
        CHECK(media.tag == "marquee");
        CHECK(media.slot == "Marquee");
        CHECK(media.kind == ExportOriginKind::Composed);
        CHECK(media.file.empty());
        REQUIRE(media.plan != nullptr);
        // The plan is the active level only, and its tag is the identity.
        CHECK(media.plan->levels.size() == 1);
        CHECK(media.plan->HasActiveLevel());
        CHECK(media.identity.size() == 40);
    }
    CHECK(snapshot.problems.empty());
    // A mix that only feeds another mix (no output tag) publishes nothing.
    p.f.AddMixConfig("Inner", "", p.mix);
    const ExportSnapshot again = p.Snapshot();
    CHECK(again.systems[0].games[0].published.size() == 1);
}

TEST_CASE("a mix configuration without a Mix publishes nothing and says so once")
{
    MixProject p("ExportMixNoMix");
    p.Game("Example Quest");
    p.f.AddMixConfig("Empty", "empty", nullptr);
    const ExportSnapshot snapshot = p.Snapshot();
    CHECK(snapshot.systems[0].games[0].published.size() == 1);
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::Note, "'Empty' has no Mix") == 1);
}

TEST_CASE("an export composes the picture at the destination, records it in the manifest and names it in the game list; a second export does nothing")
{
    MixProject p("ExportMixEndToEnd");
    p.Game("Example Quest");
    p.Game("Example Racer", "./sub/Racer.sfc", true, Blue);
    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(result.failures.empty());

    for (const char* path : {"roms/snes/media/marquee/Example Quest.png", "roms/snes/media/marquee/sub/Racer.png"})
    {
        REQUIRE(p.Has(path));
        const std::shared_ptr<GDImage> image = p.Picture(path);
        CHECK(image->width == 32);
        CHECK(image->height == 8);
    }
    const std::string list = p.GameList();
    CHECK(Contains(list, "<marquee>./media/marquee/Example Quest.png</marquee>"));
    CHECK(Contains(list, "<marquee>./media/marquee/sub/Racer.png</marquee>"));
    CHECK_FALSE(HasPartFiles(p.DestinationRoot()));

    const ExportManifest manifest = p.Manifest();
    const ExportManifestFile* record = manifest.Find("roms/snes/media/marquee/Example Quest.png");
    REQUIRE(record != nullptr);
    CHECK(record->role == ExportFileRole::Media);
    CHECK(record->game == "Example Quest");
    CHECK(record->origin.kind == ExportOriginKind::Composed);
    CHECK(record->origin.identity.size() == 40);
    // The manifest has the real size and time of the file that was written, not the estimate.
    const fs::path written = p.DestinationRoot() / "roms/snes/media/marquee/Example Quest.png";
    CHECK(record->size == fs::file_size(written));
    CHECK(record->origin.size == fs::file_size(written));
    CHECK(record->size != 32u * 8u * ExportComposedMedia::BytesPerPixel);
    CHECK(result.bytesCopied >= record->size);
    const std::string text = manifest.ToText();
    CHECK(Contains(text, "\"originKind\": \"mix\""));
    CHECK(Contains(text, "\"originPath\": \"" + record->origin.identity + "\""));
    const std::expected<ExportManifest, Error> again = ExportManifest::FromText(text);
    REQUIRE(again.has_value());
    CHECK(again->ToText() == text);

    // A second export changes nothing, in both modes.
    CHECK(p.Plan().IsEmpty());
    CHECK(p.Plan(ExportMode::ChangesOnly).IsEmpty());
    const ExportRunPlan second = p.Plan();
    const ExportRunPlanItem* kept = FindItem(second, "roms/snes/media/marquee/Example Quest.png");
    REQUIRE(kept != nullptr);
    CHECK(kept->action == ExportAction::Keep);
    CHECK(kept->reason == "unchanged");
}

TEST_CASE("a changed layer or a replaced source picture changes the tag and the picture is replaced, by Export Data and by Export New Data")
{
    MixProject p("ExportMixChanged");
    RetroGame* quest = p.Game("Example Quest");
    p.Export();
    const std::string before = p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.identity;
    const std::string pictureBefore = p.Text("roms/snes/media/marquee/Example Quest.png");

    // A property of the layout.
    TestValues::SetVector2(*p.logo->Transform(), "FitSize", 16.0f, 8.0f);
    for (const ExportMode mode : {ExportMode::Everything, ExportMode::ChangesOnly})
    {
        const ExportRunPlan plan = p.Plan(mode);
        const ExportRunPlanItem* item = FindItem(plan, "roms/snes/media/marquee/Example Quest.png");
        REQUIRE(item != nullptr);
        CHECK(item->action == ExportAction::Replace);
        CHECK(item->reason == "the mix or its pictures changed");
        CHECK(item->sizeEstimated);
        CHECK(plan.replaced == 1);
    }
    CHECK_FALSE(p.Export(ExportMode::ChangesOnly).failed);
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.identity != before);
    CHECK(p.Text("roms/snes/media/marquee/Example Quest.png") != pictureBefore);
    CHECK(p.Plan().IsEmpty());
    const std::string layoutTag = p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.identity;
    const std::string layoutPicture = p.Text("roms/snes/media/marquee/Example Quest.png");

    // A source picture that is replaced (another size and time).
    p.f.GiveGameImage(*quest, *p.source, GameImageMediaType::ClearLogo, 40, 30, Blue);
    for (const ExportMode mode : {ExportMode::Everything, ExportMode::ChangesOnly})
    {
        const ExportRunPlan plan = p.Plan(mode);
        const ExportRunPlanItem* item = FindItem(plan, "roms/snes/media/marquee/Example Quest.png");
        REQUIRE(item != nullptr);
        CHECK(item->action == ExportAction::Replace);
        CHECK(plan.replaced == 1);
    }
    CHECK_FALSE(p.Export().failed);
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.identity != layoutTag);
    CHECK(p.Text("roms/snes/media/marquee/Example Quest.png") != layoutPicture);
    CHECK(p.Plan(ExportMode::ChangesOnly).IsEmpty());
}

TEST_CASE("a game with no complete layout publishes nothing, the source's medium for the tag stays, and one note counts them")
{
    MixProject p("ExportMixNoLayout");
    p.Game("Example Quest");
    RetroGame* bare = p.Game("Bare One", {}, false);
    RetroGame* bareToo = p.Game("Bare Two", {}, false);
    bare->SetMarqueePath("./media/marquees/Bare One.png");
    bareToo->SetMarqueePath("./media/marquees/Bare Two.png");
    TestImportProject::WriteFile(p.f.project.FilesRoot() / "main/roms/snes/media/marquees/Bare One.png", "source marquee one");
    TestImportProject::WriteFile(p.f.project.FilesRoot() / "main/roms/snes/media/marquees/Bare Two.png", "source marquee two");

    const ExportSnapshot snapshot = p.Snapshot();
    const std::vector<ExportGameSnapshot>& games = snapshot.systems[0].games;
    CHECK(games[0].published.size() == 1);
    CHECK(games[1].published.empty());
    CHECK(games[2].published.empty());
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::Note, "2 game(s) have no complete layout for Marquee") == 1);
    CHECK(snapshot.problems.size() == 1);

    const ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Bare One.png"));
    // Their own marquees from the source are copied as before.
    CHECK(p.Text("roms/snes/media/marquees/Bare One.png") == "source marquee one");
    CHECK(Contains(p.GameList(), "<marquee>./media/marquees/Bare One.png</marquee>"));
}

TEST_CASE("a game that was never scraped gets what its plan gives, as in the Media tab")
{
    MixProject p("ExportMixNotScraped");
    // A second mix with a solid-colour layer: complete without any scraped picture.
    MixImage* solid = p.f.AddMix("Solid Mix", 16, 4);
    MixLayer* fill = p.f.AddLayer(*solid, "Fill");
    TestValues::SetEnum(*fill, "Kind", "SolidColor");
    TestValues::SetEnum(*fill->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*fill->Transform(), "FitSize", 16.0f, 4.0f);
    p.f.AddMixConfig("Solid", "solid", solid);
    // The game has no scraped node (it is added to the project only).
    p.f.project.AddGame(p.f.snes, "Bare Quest", "./Bare Quest.sfc", true);
    TestImportProject::WriteFile(p.f.project.FilesRoot() / "main" / "roms" / "snes" / "Bare Quest.sfc", "rom");
    const ExportSnapshot snapshot = p.Snapshot();
    REQUIRE(snapshot.systems[0].games.size() == 1);
    REQUIRE(snapshot.systems[0].games[0].published.size() == 1);
    CHECK(snapshot.systems[0].games[0].published[0].tag == "solid");
    CHECK_FALSE(p.Export().failed);
    CHECK(p.Has("roms/snes/media/solid/Bare Quest.png"));
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Bare Quest.png"));
}

TEST_CASE("a slot with the same output tag wins and the mix publishes nothing")
{
    MixProject p("ExportMixDuplicateTag");
    RetroGame* quest = p.Game("Example Quest");
    ScraperGameMediaConfig* slot = p.f.AddSlot("Marquee Slot", GameImageMediaType::Marquee);
    slot->SetOutputTag("marquee");
    const fs::path picture = p.f.GiveGameImage(*quest, *slot, GameImageMediaType::Marquee, 6, 6, Blue);
    const ExportSnapshot snapshot = p.Snapshot();
    const ExportGameSnapshot& game = snapshot.systems[0].games[0];
    REQUIRE(game.published.size() == 1);
    CHECK(game.published[0].slot == "Marquee Slot");
    CHECK(game.published[0].kind == ExportOriginKind::CacheFile);
    CHECK(CountProblems(snapshot.problems, ExportProblemKind::DuplicateDestination, "same output tag") == 1);
    CHECK_FALSE(p.Export().failed);
    CHECK(p.Text("roms/snes/media/marquee/Example Quest.png") == TestExportProject::ReadText(picture));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png")->origin.kind == ExportOriginKind::CacheFile);
}

TEST_CASE("a mix that stops publishing is removed through the manifest and its tag is dropped from the game list")
{
    MixProject p("ExportMixStops");
    p.Game("Example Quest");
    p.Game("Example Racer");
    p.Export();
    REQUIRE(Contains(p.GameList(), "<marquee>./media/marquee/Example Quest.png</marquee>"));

    // No complete layout any more for one game (its logo is gone): its picture is removed.
    const fs::path logoFile = p.f.cacheRoot / "snes" / "Example Quest" / "Logo Source.png";
    REQUIRE(fs::exists(logoFile));
    fs::remove(logoFile);
    ExportRunResult result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(result.removed == 1);
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK(p.Has("roms/snes/media/marquee/Example Racer.png"));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Quest.png") == nullptr);
    CHECK_FALSE(Contains(p.GameList(), "<marquee>./media/marquee/Example Quest.png"));
    CHECK(Contains(p.GameList(), "<marquee>./media/marquee/Example Racer.png</marquee>"));

    // The tag removed: every picture goes, no tag is left.
    p.config->SetOutputTag("");
    result = p.Export();
    CHECK_FALSE(result.failed);
    CHECK(result.removed == 1);
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Example Racer.png"));
    CHECK_FALSE(Contains(p.GameList(), "<marquee>"));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Example Racer.png") == nullptr);
}

TEST_CASE("nothing is composed when the destination takes no media")
{
    MixProject p("ExportMixOff");
    p.Game("Example Quest");
    p.destination->SetExportMedia(false);
    CHECK(p.Snapshot().systems[0].games[0].published.empty());
    const ExportRunPlan plan = p.Plan();
    CHECK(plan.composedToCopy == 0);
    CHECK_FALSE(p.Export().failed);
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK_FALSE(Contains(p.GameList(), "<marquee>"));
}

TEST_CASE("a picture that cannot be composed is a failure for that file, the others are exported, and the result is failed")
{
    MixProject p("ExportMixComposeFails");
    p.Game("Example Quest");
    p.Game("Broken Quest");
    p.Game("Example Racer");
    // The logo of one game is not a picture (the plan only looks at the file's size and time).
    {
        std::ofstream broken(p.f.cacheRoot / "snes" / "Broken Quest" / "Logo Source.png", std::ios::binary | std::ios::trunc);
        broken << "this is not a PNG";
    }
    const ExportRunResult result = p.Export();
    CHECK(result.failed);
    REQUIRE(result.failures.size() == 1);
    CHECK(Contains(result.failures[0].path, "Broken Quest.png"));
    CHECK(Contains(result.failures[0].message, "cannot be composed"));
    CHECK(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK(p.Has("roms/snes/media/marquee/Example Racer.png"));
    CHECK_FALSE(p.Has("roms/snes/media/marquee/Broken Quest.png"));
    CHECK(p.Has("roms/snes/Broken Quest.sfc"));
    CHECK(p.Manifest().Find("roms/snes/media/marquee/Broken Quest.png") == nullptr);
    CHECK_FALSE(HasPartFiles(p.DestinationRoot()));
}

TEST_CASE("a cancel leaves no part file and what was composed is recorded; the next export completes the rest")
{
    MixProject p("ExportMixCancel");
    for (int i = 0; i < 14; ++i)
        p.Game("Example Game " + std::to_string(i));
    ExportRunPlan plan = p.Plan();
    const std::size_t total = plan.added;
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    ExportExecutor executor(pool, std::make_shared<const ExportRunPlan>(plan));
    ProgressWatcher watcher(executor, 4);
    FinishedFlag finished;
    executor.ProgressChanged.Connect(&watcher, &ProgressWatcher::OnProgress);
    executor.Finished.Connect(&finished, &FinishedFlag::OnFinished);
    executor.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &finished.done));
    const ExportRunResult& cancelled = executor.Result();
    CHECK(cancelled.cancelled);
    CHECK(cancelled.added < total);
    CHECK_FALSE(HasPartFiles(p.DestinationRoot()));
    CHECK_FALSE(watcher.over);
    const ExportManifest manifest = p.Manifest();
    for (const auto& [path, file] : manifest.Files())
        CHECK(p.Has(path));
    const ExportRunResult rest = p.Export();
    CHECK_FALSE(rest.failed);
    CHECK(cancelled.added + rest.added == total);
    CHECK(p.Plan().IsEmpty());
}

TEST_CASE("the plan marks the size of a composed picture as an estimate, the totals use it, and the progress never passes the total")
{
    MixProject p("ExportMixEstimate");
    p.Game("Example Quest");
    p.Game("Example Racer");
    p.Game("Plain Game", {}, false);
    const ExportRunPlan plan = p.Plan();
    const ExportRunPlanItem* item = FindItem(plan, "roms/snes/media/marquee/Example Quest.png");
    REQUIRE(item != nullptr);
    CHECK(item->sizeEstimated);
    CHECK(item->size == 32u * 8u * ExportComposedMedia::BytesPerPixel);
    CHECK(item->plan != nullptr);
    const ExportRunPlanItem* rom = FindItem(plan, "roms/snes/Example Quest.sfc");
    REQUIRE(rom != nullptr);
    CHECK_FALSE(rom->sizeEstimated);
    CHECK(rom->plan == nullptr);
    CHECK(plan.composedToCopy == 2);
    CHECK(plan.bytesEstimated == 2u * 32u * 8u * ExportComposedMedia::BytesPerPixel);
    CHECK(plan.bytesToCopy >= plan.bytesEstimated);

    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    ExportExecutor executor(pool, std::make_shared<const ExportRunPlan>(plan));
    ProgressWatcher watcher(executor, 0);
    FinishedFlag finished;
    executor.ProgressChanged.Connect(&watcher, &ProgressWatcher::OnProgress);
    executor.Finished.Connect(&finished, &FinishedFlag::OnFinished);
    executor.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &finished.done));
    CHECK_FALSE(executor.Result().failed);
    CHECK_FALSE(watcher.over);
    CHECK(watcher.last.bytesDone == plan.bytesToCopy);
    // What was written is what the manifest says, whatever the estimate was.
    std::uint64_t real = 0;
    for (const char* path : {"roms/snes/media/marquee/Example Quest.png", "roms/snes/media/marquee/Example Racer.png"})
        real += fs::file_size(p.DestinationRoot() / path);
    CHECK(executor.Result().bytesCopied >= real);
}

TEST_CASE("the composed writer never replaces a file that appeared meanwhile for an Add, replaces for a Replace, and a cancel writes nothing")
{
    MixProject p("ExportMixWriter");
    p.Game("Example Quest");
    const ExportSnapshot snapshot = p.Snapshot();
    const MixPlan& plan = *snapshot.systems[0].games[0].published[0].plan;
    const fs::path target = p.DestinationRoot() / "media" / "one.png";

    std::atomic<bool> cancel{true};
    CHECK(ExportComposedMedia::Write(plan, target, false, &cancel).status == ExportCopyStatus::Cancelled);
    CHECK_FALSE(fs::exists(target));
    cancel = false;

    fs::create_directories(target.parent_path());
    {
        std::ofstream other(target, std::ios::binary);
        other << "somebody else's file";
    }
    const ExportCopyOutcome conflict = ExportComposedMedia::Write(plan, target, false, &cancel);
    CHECK(conflict.status == ExportCopyStatus::Conflict);
    CHECK(TestExportProject::ReadText(target) == "somebody else's file");
    CHECK_FALSE(HasPartFiles(p.DestinationRoot()));

    const ExportCopyOutcome replaced = ExportComposedMedia::Write(plan, target, true, &cancel);
    CHECK(replaced.status == ExportCopyStatus::Copied);
    CHECK(replaced.size == fs::file_size(target));
    CHECK(GDImage::DecodeFile(target).has_value());
    CHECK(ExportComposedMedia::EstimateBytes(plan) == 512);
    CHECK(ExportComposedMedia::EstimateBytes(MixPlan{}) == 0);
}

TEST_CASE("the verify option does not apply to composed pictures")
{
    MixProject p("ExportMixVerify");
    p.Game("Example Quest");
    ExportOptions options;
    options.verify = true;
    const ExportRunResult result = p.Export(ExportMode::Everything, options);
    CHECK_FALSE(result.failed);
    CHECK(p.Has("roms/snes/media/marquee/Example Quest.png"));
    CHECK(p.Plan().IsEmpty());
}

TEST_CASE("a manifest with a mix record loads, and one with kinds of the earlier step still loads")
{
    const std::string text = R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"application":"RetroManager","files":[
        {"path":"roms/snes/media/marquee/a.png","size":900,"time":1700000000,"role":"media","source":"mix","sourceId":"","share":"","sourceSize":900,"sourceTime":1700000000,"originKind":"mix","originPath":"0123456789abcdef0123456789abcdef01234567"},
        {"path":"roms/snes/media/image/a.png","size":3,"time":1700000000,"role":"media","source":"scrape cache","sourceId":"","share":"","sourceSize":3,"sourceTime":1700000000,"originKind":"cache","originPath":"snes/a/Screen.png"},
        {"path":"roms/snes/media/wheel/a.png","size":3,"time":1700000000,"role":"media","source":"local file","sourceId":"","share":"","sourceSize":3,"sourceTime":1700000000,"originKind":"file","originPath":"D:/Example/logo.png"}]})";
    const std::expected<ExportManifest, Error> manifest = ExportManifest::FromText(text);
    REQUIRE(manifest.has_value());
    CHECK(manifest->Find("roms/snes/media/marquee/a.png")->origin.kind == ExportOriginKind::Composed);
    CHECK(manifest->Find("roms/snes/media/marquee/a.png")->origin.identity == "0123456789abcdef0123456789abcdef01234567");
    CHECK(manifest->Find("roms/snes/media/image/a.png")->origin.kind == ExportOriginKind::CacheFile);
    CHECK(manifest->Find("roms/snes/media/wheel/a.png")->origin.kind == ExportOriginKind::PlaceFile);
    const std::expected<ExportManifest, Error> again = ExportManifest::FromText(manifest->ToText());
    REQUIRE(again.has_value());
    CHECK(again->ToText() == manifest->ToText());
    CHECK_FALSE(ExportManifest::FromText(R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"files":[{"path":"a.png","size":1,"time":1,"role":"media","sourceSize":1,"sourceTime":1,"originKind":"mix","originPath":""}]})").has_value());
}

TEST_CASE("snapshot time for 5,000 games with one marquee mix [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    MixProject p("ExportMixSnapshotPerf");
    // A 1920 x 360 mix with three layers (fan art, tint, logo), as the marquee mix of the application.
    auto* fanartSource = p.f.AddSharedGameSource("Fanart Source", GameImageMediaType::FanartBackground);
    MixLayer* back = p.f.AddLayer(*p.mix, "Back", fanartSource);
    TestValues::SetEnum(*back->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*back->Transform(), "FitSize", 1920.0f, 360.0f);
    MixLayer* tint = p.f.AddLayer(*p.mix, "Tint");
    TestValues::SetEnum(*tint, "Kind", "SolidColor");
    TestValues::SetEnum(*tint->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*tint->Transform(), "FitSize", 1920.0f, 360.0f);
    TestValues::SetVector2(*p.logo->Transform(), "FitSize", 1600.0f, 300.0f);
    TestMixFixture::WritePng(p.f.cacheRoot / "snes" / "SharedLogo.png", 8, 4, Red);
    TestMixFixture::WritePng(p.f.cacheRoot / "snes" / "SharedFanart.png", 8, 4, Blue);
    for (int i = 0; i < 5000; ++i)
    {
        RetroGame* game = p.f.AddGame("Example Game " + std::to_string(i));
        p.f.GiveSharedGameImage(*game, *p.source, GameImageMediaType::ClearLogo, "SharedLogo.png");
        p.f.GiveSharedGameImage(*game, *fanartSource, GameImageMediaType::FanartBackground, "SharedFanart.png");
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
    std::printf("  export snapshot, 5,000 games with one marquee mix of 3 layers (%zu mix pictures published): %.3f s\n", published, seconds);
    CHECK(published == 5000);

    p.destination->SetExportMedia(false);
    p.f.project.Save();
    const auto startOff = std::chrono::steady_clock::now();
    std::expected<ExportSnapshot, Error> without = ExportSnapshotBuilder::Build(p.f.project.Document(), request, p.f.project.Table());
    const double secondsOff = std::chrono::duration<double>(std::chrono::steady_clock::now() - startOff).count();
    REQUIRE(without.has_value());
    std::printf("  the same without media (the cost of everything else in the snapshot): %.3f s\n", secondsOff);
}
