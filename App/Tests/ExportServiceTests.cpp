// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "Export/ExportExecutor.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportFolderView.h"
#include "Export/ExportManifest.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportPlanTask.h"
#include "Export/ExportSnapshotBuilder.h"
#include "Export/ExportService.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Signals.h"
#include "Support/TestBytes.h"
#include "Support/TestExportProject.h"
#include "Support/TestImageFixture.h"
#include "Support/TestMainThread.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr std::int64_t BaseTime = 1700000000;

TestListEntry Entry(const std::string& file, const std::string& name, const std::string& image = {})
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    entry.desc = "A made-up game called " + name + ".";
    if (!image.empty())
        entry.tags["image"] = "./media/images/" + image;
    return entry;
}

// A project with a folder source "main" holding two SNES games (one with an image) and a PS2 game with a playlist of two discs, imported.
void MakeBasicProject(TestExportProject& t)
{
    t.AddFolderSource("main");
    const fs::path root = t.Project().FilesRoot() / "main";
    TestImportProject::WriteGameList(root, "snes", {Entry("Quest.sfc", "Example Quest", "Quest.png"), Entry("Racer.sfc", "Example Racer")});
    TestImportProject::WriteGameList(root, "ps2", {Entry("Saga.m3u", "Disc Saga")});
    t.WriteSourceFile("main", "snes", "Quest.sfc", "quest rom, version one", BaseTime);
    t.WriteSourceFile("main", "snes", "Racer.sfc", "racer rom", BaseTime + 10);
    t.WriteSourceFile("main", "snes", "media/images/Quest.png", "quest picture", BaseTime + 20);
    t.WriteSourceFile("main", "snes", "readme.txt", "notes that come with the system", BaseTime + 30);
    t.WriteSourceFile("main", "ps2", "Saga.m3u", "Saga (Disc 1).chd\nSaga (Disc 2).chd\n", BaseTime + 40);
    t.WriteSourceFile("main", "ps2", "Saga (Disc 1).chd", "disc one", BaseTime + 41);
    t.WriteSourceFile("main", "ps2", "Saga (Disc 2).chd", "disc two", BaseTime + 42);
    t.Project().AddSystem("snes");
    t.Project().AddSystem("ps2");
    t.ImportAll();
}

std::int64_t TimeOf(const fs::path& file)
{
    return ExportFileTimes::Of(file).value_or(-1);
}

bool HasPartFiles(const fs::path& root)
{
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().filename().string().find(".part-") != std::string::npos)
            return true;
    }
    return false;
}

std::size_t CountFiles(const fs::path& root)
{
    std::size_t count = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->is_regular_file())
            ++count;
    }
    return count;
}

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// Cancels an executor after some files.
class CancelAfter : public SignalReceiver
{
public:
    CancelAfter(ExportExecutor& executor, std::size_t files) : m_executor(executor), m_files(files) {}
    void OnProgress(const ExportProgress& progress)
    {
        if (progress.phase == ExportProgress::Phase::Copying && progress.filesDone >= m_files && !m_cancelled)
        {
            m_cancelled = true;
            m_executor.Cancel();
        }
    }

private:
    ExportExecutor& m_executor;
    std::size_t m_files;
    bool m_cancelled = false;
};

// Takes the plan of an ExportPlanTask when the group delivers it.
class PlanCatcher : public SignalReceiver
{
public:
    void OnTaskFinished(GDWorkerTask& task)
    {
        plan = std::move(static_cast<ExportPlanTask&>(task).Plan());
        delivered = true;
    }
    std::expected<ExportRunPlan, Error> plan{std::unexpected(Error("none"))};
    bool delivered = false;
};

class FinishedFlag : public SignalReceiver
{
public:
    void OnFinished(const ExportRunResult&) { done = true; }
    bool done = false;
};

} // namespace

TEST_CASE("the first export copies ROM sets, media and system text files, writes the game lists and the manifest; the second changes nothing")
{
    TestExportProject t("ExportFirstSecond");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");

    const ExportRunResult first = t.Export(dest);
    CHECK_FALSE(first.failed);
    CHECK_FALSE(first.cancelled);
    CHECK(first.failures.empty());
    CHECK(first.added == 7);
    CHECK(first.gameListsWritten == 2);
    CHECK(TestExportProject::ReadText(root / "roms/snes/Quest.sfc") == "quest rom, version one");
    CHECK(TestExportProject::ReadText(root / "roms/snes/media/images/Quest.png") == "quest picture");
    CHECK(TestExportProject::ReadText(root / "roms/snes/readme.txt") == "notes that come with the system");
    CHECK(TestExportProject::ReadText(root / "roms/ps2/Saga (Disc 2).chd") == "disc two");
    // The modification time of a copy is the source's.
    CHECK(TimeOf(root / "roms/snes/Quest.sfc") == BaseTime);
    CHECK(TimeOf(root / "roms/ps2/Saga (Disc 1).chd") == BaseTime + 41);
    const std::string list = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    CHECK(Contains(list, "<path>./Quest.sfc</path>"));
    CHECK(Contains(list, "<image>./media/images/Quest.png</image>"));
    CHECK(Contains(list, "<name>Example Racer</name>"));
    const auto manifest = ExportManifest::Load(root);
    REQUIRE(manifest.has_value());
    CHECK(manifest->Find("roms/snes/Quest.sfc")->role == ExportFileRole::Rom);
    CHECK(manifest->Find("roms/snes/media/images/Quest.png")->role == ExportFileRole::Media);
    CHECK(manifest->Find("roms/ps2/Saga (Disc 1).chd")->role == ExportFileRole::Artifact);
    CHECK(manifest->Find("roms/snes/gamelist.xml")->origin.generated);
    CHECK_FALSE(manifest->Find("roms/snes/Quest.sfc")->origin.generated);
    CHECK(manifest->Pending().empty());
    CHECK_FALSE(HasPartFiles(root));
    CHECK(first.LastExportText(BaseTime).find("Export Data") != std::string::npos);

    const std::int64_t listTime = TimeOf(root / "roms/snes/gamelist.xml");
    const ExportRunPlan plan = t.Plan(dest);
    CHECK(plan.IsEmpty());
    const ExportRunResult second = t.Export(dest);
    CHECK(second.added == 0);
    CHECK(second.replaced == 0);
    CHECK(second.removed == 0);
    CHECK(second.gameListsWritten == 0);
    CHECK(second.gameListsKept == 2);
    CHECK(second.bytesCopied == 0);
    CHECK(TimeOf(root / "roms/snes/gamelist.xml") == listTime);
    CHECK_FALSE(second.failed);
}

TEST_CASE("unknown files and saves under roms survive; device play state survives; unrelated entries survive")
{
    TestExportProject t("ExportSurvive");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);

    // The device: saves and a note, and play state in its game list (the device's own `<game>` and an extra element too).
    TestImportProject::WriteFile(root / "roms/snes/saves/Quest.srm", "save data");
    TestImportProject::WriteFile(root / "roms/snes/my notes.txt", "mine");
    std::string list = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    const std::size_t at = list.find("<name>Example Quest</name>");
    REQUIRE(at != std::string::npos);
    list.insert(at, "<playcount>12</playcount><lastplayed>20250101T101010</lastplayed><favorite>true</favorite><devicenote>x</devicenote>");
    list.insert(list.find("</gameList>"), "<game><path>./Device Game.sfc</path><name>Device Game</name></game>");
    TestImportProject::WriteFile(root / "roms/snes/gamelist.xml", list);

    // The project changes: a new description.
    t.Project().Game("snes", "Example Quest")->SetDescription("A changed description.");
    const ExportRunResult again = t.Export(dest);
    CHECK_FALSE(again.failed);
    CHECK(again.gameListsWritten == 1);
    CHECK(TestExportProject::ReadText(root / "roms/snes/saves/Quest.srm") == "save data");
    CHECK(TestExportProject::ReadText(root / "roms/snes/my notes.txt") == "mine");
    const std::string merged = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    CHECK(Contains(merged, "<playcount>12</playcount>"));
    CHECK(Contains(merged, "<lastplayed>20250101T101010</lastplayed>"));
    CHECK(Contains(merged, "<favorite>true</favorite>"));
    CHECK(Contains(merged, "<devicenote>x</devicenote>"));
    CHECK(Contains(merged, "A changed description."));
    CHECK(Contains(merged, "Device Game"));
    // The game list that was there is kept as the backup, and the backup is recorded.
    CHECK(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml.retromanager.bak"), "<devicenote>x</devicenote>"));
    const auto manifest = ExportManifest::Load(root);
    REQUIRE(manifest.has_value());
    CHECK(manifest->Find("roms/snes/gamelist.xml.retromanager.bak")->role == ExportFileRole::Backup);
    // Writing again with nothing changed leaves the list as it is.
    CHECK(t.Export(dest).gameListsWritten == 0);
}

TEST_CASE("a game taken out of the project loses its files and its entry, and nothing else")
{
    TestExportProject t("ExportRemoveGame");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    TestImportProject::WriteFile(root / "roms/snes/saves/Racer.srm", "save data");
    TestImportProject::WriteFile(root / "bios/some bios.bin", "not ours");

    t.Project().Game("snes", "Example Quest")->SetIsIncluded(false);
    const ExportRunResult result = t.Export(dest);
    CHECK_FALSE(result.failed);
    CHECK(result.removed == 2);
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/Quest.sfc"));
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media/images/Quest.png"));
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media"));
    CHECK(TestExportProject::Exists(root / "roms/snes/Racer.sfc"));
    CHECK(TestExportProject::Exists(root / "roms/snes/saves/Racer.srm"));
    CHECK(TestExportProject::Exists(root / "bios/some bios.bin"));
    CHECK(TestExportProject::Exists(root / "roms/ps2/Saga.m3u"));
    const std::string list = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    CHECK_FALSE(Contains(list, "Quest.sfc"));
    CHECK(Contains(list, "Racer.sfc"));
    CHECK_FALSE(ExportManifest::Load(root)->Find("roms/snes/Quest.sfc") != nullptr);
}

TEST_CASE("the manifest records the system and game of each file; the plan and the result name them for a removal")
{
    TestExportProject t("ExportOwners");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    auto manifest = ExportManifest::Load(root);
    REQUIRE(manifest.has_value());
    CHECK(manifest->Find("roms/snes/Quest.sfc")->system == "snes");
    CHECK(manifest->Find("roms/snes/Quest.sfc")->game == "Example Quest");
    CHECK(manifest->Find("roms/snes/media/images/Quest.png")->game == "Example Quest");
    CHECK(manifest->Find("roms/ps2/Saga (Disc 2).chd")->game == "Disc Saga");
    CHECK(manifest->Find("roms/snes/readme.txt")->system == "snes");
    CHECK(manifest->Find("roms/snes/readme.txt")->game.empty());
    CHECK(manifest->Find("roms/snes/gamelist.xml")->system == "snes");

    t.Project().Game("snes", "Example Quest")->SetIsIncluded(false);
    const ExportRunPlan plan = t.Plan(dest, ExportMode::ChangesOnly);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.removeCount == 2);
    REQUIRE(report.rows.size() >= 2);
    for (std::size_t i = 0; i < 2; ++i)
    {
        CHECK(report.rows[i].action == ExportPlanRowAction::Remove);
        CHECK(report.rows[i].system == "snes");
        CHECK(report.rows[i].game == "Example Quest");
    }
    CHECK(report.ProblemCount() == 0);
    const ExportRunResult result = ExportService::Execute(plan);
    REQUIRE(result.removedFiles.size() == 2);
    CHECK(result.removedFiles[0].game == "Example Quest");
    CHECK(result.removedFiles[0].system == "snes");
    CHECK(result.removedFiles[0].path == "roms/snes/Quest.sfc");
}

TEST_CASE("a manifest from before systems and games were recorded still works: the display falls back to the path, and the next export refreshes the records")
{
    TestExportProject t("ExportOldManifest");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    // the shape of the older manifest: the fields are not there
    {
        auto manifest = ExportManifest::Load(root);
        REQUIRE(manifest.has_value());
        ExportManifest old;
        for (const auto& [path, file] : manifest->Files())
        {
            ExportManifestFile copy = file;
            copy.system.clear();
            copy.game.clear();
            old.Set(std::move(copy));
        }
        REQUIRE(old.Save(root).has_value());
        CHECK(old.ToText().find("\"game\"") == std::string::npos);
    }
    // nothing changed: the plan is empty (an old manifest is as good as a new one) and the old records are refreshed by the export
    CHECK(t.Plan(dest, ExportMode::ChangesOnly).IsEmpty());
    const std::int64_t questTime = TimeOf(root / "roms/snes/Quest.sfc");
    REQUIRE_FALSE(t.Export(dest, ExportMode::ChangesOnly).failed);
    CHECK(TimeOf(root / "roms/snes/Quest.sfc") == questTime);
    auto refreshed = ExportManifest::Load(root);
    REQUIRE(refreshed.has_value());
    CHECK(refreshed->Find("roms/snes/Quest.sfc")->game == "Example Quest");
    CHECK(refreshed->Find("roms/snes/Quest.sfc")->system == "snes");
    CHECK(refreshed->Find("roms/snes/media/images/Quest.png")->game == "Example Quest");

    // a removal from an old record: the system comes from the path, the game from the project's games that are not exported (by the path of
    // its ROM); a file that is not a game's ROM stays without a name; so does a file of a game the project does not have
    {
        ExportManifest old;
        for (const auto& [path, file] : refreshed->Files())
        {
            ExportManifestFile copy = file;
            copy.system.clear();
            copy.game.clear();
            old.Set(std::move(copy));
        }
        TestImportProject::WriteFile(root / "roms/snes/Ghost.sfc", "ghost");
        ExportManifestFile ghost;
        ghost.path = "roms/snes/Ghost.sfc";
        ghost.role = ExportFileRole::Rom;
        ghost.size = 5;
        ghost.time = TimeOf(root / "roms/snes/Ghost.sfc");
        ghost.origin.generated = true;
        old.Set(ghost);
        REQUIRE(old.Save(root).has_value());
    }
    t.Project().Game("snes", "Example Quest")->SetIsIncluded(false);
    const ExportRunPlan plan = t.Plan(dest, ExportMode::ChangesOnly);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.removeCount == 3);
    const ExportPlanRow* rom = nullptr;
    const ExportPlanRow* media = nullptr;
    const ExportPlanRow* ghostRow = nullptr;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.path == "roms/snes/Quest.sfc")
            rom = &row;
        if (row.path == "roms/snes/media/images/Quest.png")
            media = &row;
        if (row.path == "roms/snes/Ghost.sfc")
            ghostRow = &row;
    }
    REQUIRE(rom != nullptr);
    REQUIRE(media != nullptr);
    REQUIRE(ghostRow != nullptr);
    CHECK(rom->system == "snes");
    CHECK(rom->game == "Example Quest");
    CHECK(media->system == "snes");
    CHECK(media->game.empty());
    CHECK(ghostRow->system == "snes");
    CHECK(ghostRow->game.empty());
    // the Output panel's list of removed files names the game too
    const ExportRunResult result = ExportService::Execute(plan);
    bool named = false;
    for (const ExportRemovedFile& removed : result.removedFiles)
        named = named || (removed.path == "roms/snes/Quest.sfc" && removed.game == "Example Quest" && removed.system == "snes");
    CHECK(named);
}

TEST_CASE("an old manifest: a file of an included game that is replaced is named from the wanted files")
{
    TestExportProject t("ExportOldManifestReplace");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    auto manifest = ExportManifest::Load(root);
    REQUIRE(manifest.has_value());
    ExportManifest old;
    for (const auto& [path, file] : manifest->Files())
    {
        ExportManifestFile copy = file;
        copy.system.clear();
        copy.game.clear();
        old.Set(std::move(copy));
    }
    REQUIRE(old.Save(root).has_value());
    t.WriteSourceFile("main", "snes", "Quest.sfc", "quest rom, version two, longer", BaseTime + 500);
    const ExportPlanReport report = ExportPlanReport::Build(t.Plan(dest), std::nullopt);
    REQUIRE(report.replaceCount == 1);
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.action == ExportPlanRowAction::Replace)
        {
            CHECK(row.system == "snes");
            CHECK(row.game == "Example Quest");
        }
    }
}

TEST_CASE("a ROM that changed in the source is replaced; the old file stays until the new one is complete")
{
    TestExportProject t("ExportReplace");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    t.WriteSourceFile("main", "snes", "Quest.sfc", "quest rom, version TWO, longer", BaseTime + 5000);
    const ExportRunResult result = t.Export(dest);
    CHECK(result.replaced == 1);
    CHECK(result.added == 0);
    CHECK(TestExportProject::ReadText(root / "roms/snes/Quest.sfc") == "quest rom, version TWO, longer");
    CHECK(TimeOf(root / "roms/snes/Quest.sfc") == BaseTime + 5000);
    CHECK_FALSE(HasPartFiles(root));
    // Only the time changed: also a change.
    t.WriteSourceFile("main", "snes", "Racer.sfc", "racer rom", BaseTime + 99999);
    CHECK(t.Export(dest).replaced == 1);
}

TEST_CASE("a file RetroManager wrote and the user changed is not removed, and a file in the way is never replaced")
{
    TestExportProject t("ExportUserFiles");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    // A file of the user's where a ROM is to go.
    TestImportProject::WriteFile(root / "roms/snes/Racer.sfc", "the user's own file");
    const ExportRunResult first = t.Export(dest);
    CHECK(first.conflicts == 1);
    CHECK(TestExportProject::ReadText(root / "roms/snes/Racer.sfc") == "the user's own file");
    CHECK_FALSE(ExportManifest::Load(root)->Find("roms/snes/Racer.sfc") != nullptr);
    bool reported = false;
    for (const ExportProblem& problem : first.problems)
        reported = reported || (problem.kind == ExportProblemKind::Conflict && problem.path == "roms/snes/Racer.sfc");
    CHECK(reported);

    // The user changes a file we wrote; the game then leaves the project.
    TestImportProject::WriteFile(root / "roms/snes/Quest.sfc", "edited by the user");
    t.Project().Game("snes", "Example Quest")->SetIsIncluded(false);
    const ExportRunResult second = t.Export(dest);
    CHECK(TestExportProject::ReadText(root / "roms/snes/Quest.sfc") == "edited by the user");
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media/images/Quest.png"));
    CHECK_FALSE(ExportManifest::Load(root)->Find("roms/snes/Quest.sfc") != nullptr);
}

TEST_CASE("a manifest that is corrupt, newer or has a path that leaves the folder stops the export before anything is written")
{
    TestExportProject t("ExportBadManifest");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    TestImportProject::WriteFile(root / "keep.txt", "outside");
    const fs::path file = ExportManifest::FileFor(root);
    const char* const bad[] = {"{ not json", R"({"$format":"RetroManager.ExportManifest","$formatVersion":9,"files":[]})",
                               R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"files":[{"path":"../keep.txt","size":1,"time":0,"role":"rom","generated":true}]})",
                               R"({"$format":"RetroManager.ExportManifest","$formatVersion":1,"files":[{"path":"C:/keep.txt","size":1,"time":0,"role":"rom","generated":true}]})"};
    for (const char* text : bad)
    {
        TestImportProject::WriteFile(file, text);
        const auto plan = ExportService::Plan(t.Project().Document(), t.Request(dest), t.Project().Table());
        INFO("manifest: " << text);
        CHECK_FALSE(plan.has_value());
        const auto run = ExportService::Run(t.Project().Document(), t.Request(dest), t.Project().Table());
        CHECK_FALSE(run.has_value());
        CHECK(TestExportProject::ReadText(file) == text);
        CHECK(CountFiles(root) == 2);
    }
}

TEST_CASE("a cancel in the middle leaves no partial file and a state the next export completes")
{
    TestExportProject t("ExportCancel");
    MakeBasicProject(t);
    // More files, so that there is a middle.
    for (int i = 0; i < 12; ++i)
        t.WriteSourceFile("main", "snes", "Extra " + std::to_string(i) + ".sfc", std::string(300000, static_cast<char>('a' + i)), BaseTime + 100 + i);
    t.Project().System("snes");
    t.ImportAll();
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");

    ExportRunPlan plan = t.Plan(dest);
    const std::size_t total = plan.added;
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    ExportExecutor executor(pool, std::make_shared<const ExportRunPlan>(plan));
    CancelAfter canceller(executor, 3);
    FinishedFlag finished;
    executor.ProgressChanged.Connect(&canceller, &CancelAfter::OnProgress);
    executor.Finished.Connect(&finished, &FinishedFlag::OnFinished);
    executor.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &finished.done));
    const ExportRunResult& cancelled = executor.Result();
    CHECK(cancelled.cancelled);
    CHECK(cancelled.added < total);
    CHECK(cancelled.added >= 3);
    CHECK_FALSE(HasPartFiles(root));
    // No game list was written, nothing removed; the manifest knows what was copied.
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/gamelist.xml"));
    const auto manifest = ExportManifest::Load(root);
    REQUIRE(manifest.has_value());
    std::size_t recorded = 0;
    for (const auto& [path, file] : manifest->Files())
    {
        ++recorded;
        CHECK(TestExportProject::Exists(root / path));
    }
    CHECK(recorded == cancelled.added);
    CHECK(cancelled.added + cancelled.replaced <= total);

    // Running again completes it.
    const ExportRunResult rest = t.Export(dest);
    CHECK_FALSE(rest.failed);
    CHECK(rest.added == total - cancelled.added);
    CHECK(rest.conflicts == 0);
    CHECK(TestExportProject::Exists(root / "roms/snes/gamelist.xml"));
    CHECK(t.Plan(dest).IsEmpty());
    CHECK(TestExportProject::ReadText(root / "roms/snes/Extra 3.sfc") == std::string(300000, 'd'));
}

TEST_CASE("an interrupted export (files copied, manifest not updated) is resumed: the files are taken as ours")
{
    TestExportProject t("ExportResume");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    // What a crash leaves: two files copied with the source's time, a manifest that only has them as pending.
    fs::create_directories(root / "roms/snes");
    TestImportProject::WriteFile(root / "roms/snes/Quest.sfc", "quest rom, version one");
    REQUIRE(ExportFileTimes::Set(root / "roms/snes/Quest.sfc", BaseTime));
    TestImportProject::WriteFile(root / "roms/snes/Racer.sfc", "racer rom");
    REQUIRE(ExportFileTimes::Set(root / "roms/snes/Racer.sfc", BaseTime + 10));
    ExportManifest manifest;
    manifest.MarkPending({"roms/snes/Quest.sfc", "roms/snes/Racer.sfc", "roms/snes/media/images/Quest.png"});
    REQUIRE(manifest.Save(root).has_value());

    const ExportRunPlan plan = t.Plan(dest);
    CHECK(plan.conflicts == 0);
    const ExportRunResult result = t.Export(dest);
    CHECK_FALSE(result.failed);
    CHECK(result.added == 5);
    CHECK(ExportManifest::Load(root)->Find("roms/snes/Quest.sfc") != nullptr);
    CHECK(ExportManifest::Load(root)->Pending().empty());
    CHECK(t.Plan(dest).IsEmpty());
}

TEST_CASE("a copy that fails is recorded and marks the export failed; the other files are copied")
{
    TestExportProject t("ExportCopyFailure");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    // The destination cannot take media: a file is where the folder "media" must be.
    fs::create_directories(root / "roms/snes");
    TestImportProject::WriteFile(root / "roms/snes/media", "a file, not a folder");
    ExportRunPlan plan = t.Plan(dest);
    // The source of one ROM goes away between the plan and the copy.
    fs::remove(t.SourcePath("main", "snes", "Racer.sfc"));
    const ExportRunResult result = ExportService::Execute(std::move(plan));
    CHECK(result.failed);
    REQUIRE(result.failures.size() >= 2);
    bool media = false;
    bool racer = false;
    for (const ExportFailure& failure : result.failures)
    {
        media = media || failure.path == "roms/snes/media/images/Quest.png";
        racer = racer || failure.path == "roms/snes/Racer.sfc";
        CHECK_FALSE(failure.message.empty());
    }
    CHECK(media);
    CHECK(racer);
    CHECK(TestExportProject::ReadText(root / "roms/snes/Quest.sfc") == "quest rom, version one");
    CHECK_FALSE(HasPartFiles(root));
    CHECK(ExportManifest::Load(root)->Find("roms/snes/Quest.sfc") != nullptr);
    CHECK(ExportManifest::Load(root)->Find("roms/snes/Racer.sfc") == nullptr);
    CHECK(result.SummaryText().find("failure") != std::string::npos);
}

TEST_CASE("an export from a disk image: a read error in the image marks the export failed")
{
    TestShareTree tree;
    tree.AddDirectory("/roms");
    tree.AddDirectory("/roms/snes");
    TestListEntry quest = Entry("Quest.sfc", "Example Quest");
    TestListEntry racer = Entry("Racer.sfc", "Example Racer");
    tree.AddFile("/roms/snes/gamelist.xml", TestBytes::FromText(TestImportProject::GameListXml({quest, racer})));
    tree.AddFile("/roms/snes/Quest.sfc", TestBytes::Pattern(70000, 3));
    tree.AddFile("/roms/snes/Racer.sfc", TestBytes::Pattern(9000, 4));
    TestImageFixture fixture("ExportImageSource", 4096, tree);

    TestExportProject t("ExportImage");
    t.Project().AddImage("Image", fixture.ImagePath().generic_string(), true, true);
    t.Project().AddSystem("snes");
    t.ImportAll();
    REQUIRE(t.Project().GameCount("snes") == 2);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    const ExportRunResult good = t.Export(dest);
    CHECK_FALSE(good.failed);
    CHECK(good.added == 2);
    CHECK(TestBytes::ToText(TestBytes::Pattern(9000, 4)) == TestExportProject::ReadText(root / "roms/snes/Racer.sfc"));
    CHECK(TestBytes::ToText(TestBytes::Pattern(70000, 3)) == TestExportProject::ReadText(root / "roms/snes/Quest.sfc"));
    CHECK(t.Plan(dest).IsEmpty());

    // The same image with the extent tree of one file damaged.
    std::vector<std::byte> bytes = fixture.Disk().bytes;
    TestBytes::Put16(bytes, fixture.Disk().shareOffset + fixture.Ext4().InodeOffset("/roms/snes/Quest.sfc") + 0x28, 0);
    const fs::path damagedPath = fixture.WriteVariant("Damaged.img", bytes);
    TestExportProject broken("ExportImageDamaged");
    broken.Project().AddImage("Image", damagedPath.generic_string(), true, true);
    broken.Project().AddSystem("snes");
    broken.ImportAll();
    REQUIRE(broken.Project().GameCount("snes") == 2);
    Destination* target = broken.AddDestination("a");
    const fs::path brokenRoot = broken.DestinationRoot("a");
    const ExportRunResult failed = broken.Export(target);
    CHECK(failed.failed);
    CHECK(failed.added == 1);
    REQUIRE(failed.failures.size() == 1);
    CHECK(failed.failures[0].path == "roms/snes/Quest.sfc");
    CHECK(Contains(failed.failures[0].message, "extent"));
    CHECK(TestExportProject::Exists(brokenRoot / "roms/snes/Racer.sfc"));
    CHECK_FALSE(TestExportProject::Exists(brokenRoot / "roms/snes/Quest.sfc"));
    CHECK_FALSE(HasPartFiles(brokenRoot));
}

TEST_CASE("media can be left out and put back; the game list follows")
{
    TestExportProject t("ExportMediaFlag");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    dest->SetExportMedia(false);
    REQUIRE_FALSE(t.Export(dest).failed);
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media"));
    CHECK_FALSE(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml"), "<image>"));

    dest->SetExportMedia(true);
    const ExportRunResult on = t.Export(dest);
    CHECK(on.added == 1);
    CHECK(TestExportProject::Exists(root / "roms/snes/media/images/Quest.png"));
    CHECK(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml"), "<image>./media/images/Quest.png</image>"));

    dest->SetExportMedia(false);
    const ExportRunResult off = t.Export(dest);
    CHECK(off.removed == 1);
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media"));
    CHECK_FALSE(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml"), "Quest.png"));
}

TEST_CASE("metadata only copies media and writes lists, game lists only writes lists, and neither touches ROM files")
{
    TestExportProject t("ExportModes");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");

    const ExportRunResult lists = t.Export(dest, ExportMode::GamelistsOnly);
    CHECK_FALSE(lists.failed);
    CHECK(lists.added == 0);
    CHECK(lists.gameListsWritten == 2);
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/Quest.sfc"));
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/media"));
    // The list names no image: the file is not there.
    CHECK_FALSE(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml"), "<image>"));

    const ExportRunResult metadata = t.Export(dest, ExportMode::MetadataOnly);
    CHECK_FALSE(metadata.failed);
    CHECK(metadata.added == 1);
    CHECK(TestExportProject::Exists(root / "roms/snes/media/images/Quest.png"));
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/Quest.sfc"));
    CHECK(Contains(TestExportProject::ReadText(root / "roms/snes/gamelist.xml"), "<image>./media/images/Quest.png</image>"));

    // Export New Data then adds the rest, and a second one finds nothing to do.
    const ExportRunResult changes = t.Export(dest, ExportMode::ChangesOnly);
    CHECK(changes.added == 6);
    CHECK(t.Plan(dest, ExportMode::ChangesOnly).IsEmpty());
    CHECK(t.Plan(dest, ExportMode::Everything).IsEmpty());
}

TEST_CASE("Export New Data does not put back a file the user deleted at the destination, Export Data does")
{
    TestExportProject t("ExportNewData");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    fs::remove(root / "roms/snes/Racer.sfc");
    CHECK(t.Plan(dest, ExportMode::ChangesOnly).IsEmpty());
    CHECK(t.Export(dest, ExportMode::ChangesOnly).added == 0);
    CHECK_FALSE(TestExportProject::Exists(root / "roms/snes/Racer.sfc"));
    CHECK(t.Export(dest, ExportMode::Everything).added == 1);
    CHECK(TestExportProject::Exists(root / "roms/snes/Racer.sfc"));
}

TEST_CASE("the same project exported to two destinations")
{
    TestExportProject t("ExportTwo");
    MakeBasicProject(t);
    Destination* a = t.AddDestination("a");
    Destination* b = t.AddDestination("b");
    b->SetExportMedia(false);
    REQUIRE_FALSE(t.Export(a).failed);
    REQUIRE_FALSE(t.Export(b).failed);
    CHECK(TestExportProject::Exists(t.DestinationRoot("a") / "roms/snes/media/images/Quest.png"));
    CHECK_FALSE(TestExportProject::Exists(t.DestinationRoot("b") / "roms/snes/media/images/Quest.png"));
    CHECK(TestExportProject::ReadText(t.DestinationRoot("a") / "roms/ps2/Saga.m3u") == TestExportProject::ReadText(t.DestinationRoot("b") / "roms/ps2/Saga.m3u"));
    // Each has a manifest of its own, and a change reaches each one by itself.
    t.Project().Game("ps2", "Disc Saga")->SetIsIncluded(false);
    CHECK(t.Export(a).removed == 3);
    CHECK(TestExportProject::Exists(t.DestinationRoot("b") / "roms/ps2/Saga.m3u"));
    CHECK(t.Export(b).removed == 3);
    CHECK_FALSE(TestExportProject::Exists(t.DestinationRoot("b") / "roms/ps2/Saga (Disc 1).chd"));
}

TEST_CASE("a game list that is not well-formed is not overwritten; the files are still copied and the export is failed")
{
    TestExportProject t("ExportBadList");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    TestImportProject::WriteFile(root / "roms/snes/gamelist.xml", "<gameList><game><path>./a.sfc</path>");
    const ExportRunResult result = t.Export(dest);
    CHECK(result.failed);
    CHECK(result.added == 7);
    CHECK(result.gameListsWritten == 1);
    CHECK(TestExportProject::ReadText(root / "roms/snes/gamelist.xml") == "<gameList><game><path>./a.sfc</path>");
    bool reported = false;
    for (const ExportProblem& problem : result.problems)
        reported = reported || (problem.kind == ExportProblemKind::GameListUnreadable && problem.system == "snes");
    CHECK(reported);
}

TEST_CASE("the second export of a project is byte-identical for the game lists, and a changed destination list is merged, not replaced blindly")
{
    TestExportProject t("ExportStableList");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    const std::string first = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    t.Project().Game("snes", "Example Racer")->SetSortName("Racer, Example");
    REQUIRE_FALSE(t.Export(dest).failed);
    const std::string second = TestExportProject::ReadText(root / "roms/snes/gamelist.xml");
    CHECK(second != first);
    CHECK(Contains(second, "<sortname>Racer, Example</sortname>"));
    REQUIRE_FALSE(t.Export(dest).failed);
    CHECK(TestExportProject::ReadText(root / "roms/snes/gamelist.xml") == second);
    // The backup is the list before the last change.
    CHECK(TestExportProject::ReadText(root / "roms/snes/gamelist.xml.retromanager.bak") == first);
}

TEST_CASE("nothing is removed while a source cannot be read")
{
    TestExportProject t("ExportSourceGone");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);
    fs::rename(t.Project().FilesRoot() / "main", t.Project().FilesRoot() / "main-away");
    const ExportRunPlan plan = t.Plan(dest);
    CHECK(plan.removed == 0);
    CHECK(plan.forgotten == 0);
    bool reported = false;
    for (const ExportProblem& problem : plan.problems)
        reported = reported || problem.kind == ExportProblemKind::SourceUnavailable;
    CHECK(reported);
    const ExportRunResult result = t.Export(dest);
    CHECK(result.removed == 0);
    CHECK(TestExportProject::Exists(root / "roms/snes/Quest.sfc"));
    CHECK(ExportManifest::Load(root)->Find("roms/snes/Quest.sfc") != nullptr);
}

TEST_CASE("the destination folder must exist: a missing share is not created")
{
    TestExportProject t("ExportNoFolder");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    fs::remove_all(t.DestinationRoot("a"));
    const auto plan = ExportService::Plan(t.Project().Document(), t.Request(dest), t.Project().Table());
    REQUIRE_FALSE(plan.has_value());
    CHECK(Contains(plan.error().ToString(), "does not exist"));
    CHECK_FALSE(fs::exists(t.DestinationRoot("a")));
}

TEST_CASE("the plan is made on a worker with ExportPlanTask, and the folder view answers the same from a listing and from stats")
{
    TestExportProject t("ExportPlanTask");
    MakeBasicProject(t);
    Destination* dest = t.AddDestination("a");
    const fs::path root = t.DestinationRoot("a");
    REQUIRE_FALSE(t.Export(dest).failed);

    auto snapshot = ExportSnapshotBuilder::Build(t.Project().Document(), t.Request(dest), t.Project().Table());
    REQUIRE(snapshot.has_value());
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    GDTaskGroup group;
    PlanCatcher catcher;
    group.TaskFinished.Connect(&catcher, &PlanCatcher::OnTaskFinished);
    pool.Submit(std::make_unique<ExportPlanTask>(std::make_shared<const ExportSnapshot>(std::move(*snapshot))), &group);
    REQUIRE(TestMainThread::DrainUntil(queue, &catcher.delivered));
    REQUIRE(catcher.plan.has_value());
    CHECK(catcher.plan->IsEmpty());
    CHECK(catcher.plan->kept == 7);

    ExportFolderView listed(root);
    REQUIRE(listed.Preload({"snes", "ps2", "nothing"}, nullptr).has_value());
    ExportFolderView statted(root);
    for (const char* path : {"roms/snes/Quest.sfc", "roms/snes/media", "roms/snes/media/images/Quest.png", "roms/ps2/Saga.m3u", "roms/snes/absent.sfc", "roms/nothing/x.sfc"})
    {
        INFO("path: " << path);
        const ExportDestinationFile a = listed.Find(path);
        const ExportDestinationFile b = statted.Find(path);
        CHECK(a.exists == b.exists);
        CHECK(a.isDirectory == b.isDirectory);
        CHECK(a.size == b.size);
        CHECK(a.time == b.time);
    }
    CHECK(listed.Find("roms/snes/Quest.sfc").size == 22);
    CHECK(listed.PreloadedCount() > 5);
    const auto text = listed.ReadText("roms/snes/gamelist.xml");
    REQUIRE(text.has_value());
    REQUIRE(text->has_value());
    CHECK(Contains(**text, "Example Quest"));
    CHECK_FALSE(listed.ReadText("roms/snes/none.xml")->has_value());
}

TEST_CASE("copy speed with and without verification [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    TestExportProject t("ExportPerfCopy");
    t.AddFolderSource("main");
    t.Project().AddSystem("snes");
    constexpr int Files = 32;
    constexpr std::size_t FileBytes = 8 * 1024 * 1024;
    for (int i = 0; i < Files; ++i)
        t.WriteSourceFile("main", "snes", "Big " + std::to_string(i) + ".sfc", std::string(FileBytes, static_cast<char>('a' + i % 26)), BaseTime + i);
    t.ImportAll();
    const double megabytes = static_cast<double>(Files) * static_cast<double>(FileBytes) / (1024.0 * 1024.0);
    for (const bool verify : {false, true})
    {
        Destination* dest = t.AddDestination(verify ? "verify" : "plain");
        ExportOptions options;
        options.verify = verify;
        const ExportRunPlan plan = t.Plan(dest);
        const auto start = std::chrono::steady_clock::now();
        const ExportRunResult result = ExportService::Execute(plan, options);
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("  export of %d files, %.0f MB, 4 workers, verify %s: %.3f s (%.0f MB/s)\n", Files, megabytes, verify ? "on " : "off", seconds, megabytes / seconds);
        CHECK_FALSE(result.failed);
    }
}
