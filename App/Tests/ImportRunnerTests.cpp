// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <format>
#include <string>
#include <vector>

#include "Data/Games/RetroSystem.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Hashing/HashGamesRunner.h"
#include "Hashing/HashGamesService.h"
#include "Import/ImportRunner.h"
#include "Support/TestImportProject.h"
#include "Support/TestMainThread.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

struct Watcher : SignalReceiver
{
    bool finished = false;
    int finishedCount = 0;
    int progressCount = 0;
    ImportResult result;
    void OnFinished(const ImportResult& value)
    {
        finished = true;
        ++finishedCount;
        result = value;
    }
    void OnProgress(const ImportProgress&) { ++progressCount; }
};

// A project with `systems` systems of `games` made-up games each in one share folder.
void MakeBigShare(TestImportProject& project, int systems, int games)
{
    static const char* Names[] = {"snes", "nes"};
    for (int s = 0; s < systems; ++s)
    {
        std::vector<TestListEntry> entries;
        for (int g = 0; g < games; ++g)
        {
            TestListEntry entry;
            entry.path = std::format("./Game {}.sfc", g);
            entry.name = std::format("Made-up Game {}", g);
            entries.push_back(entry);
            TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / Names[s] / entry.path);
        }
        TestImportProject::WriteGameList(project.FilesRoot() / "share", Names[s], entries);
        project.AddSystem(Names[s]);
    }
    project.AddFolder("Share", "files/share", true, true);
}

} // namespace

TEST_CASE("The runner reads on the pool, plans and applies in slices as one undo step")
{
    TestImportProject project("RunnerBasic");
    MakeBigShare(project, 2, 40);
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 4);
    ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
    runner.SetSliceBudget(std::chrono::milliseconds(0)); // one item per slice
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.ProgressChanged.Connect(&watcher, &Watcher::OnProgress);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK(watcher.finishedCount == 1);
    CHECK_FALSE(watcher.result.cancelled);
    CHECK_FALSE(watcher.result.failed);
    CHECK(watcher.result.applied.created == 80);
    CHECK(project.GameCount("snes") == 40);
    CHECK(project.GameCount("nes") == 40);
    CHECK(project.Stack().Count() == 1);
    CHECK(watcher.progressCount > 80); // a progress report per slice
    CHECK(runner.Progress().phase == ImportProgress::Phase::Done);
    project.Stack().Undo();
    CHECK(project.GameCount("snes") == 0);
}

TEST_CASE("The runner fails cleanly when a system does not exist")
{
    TestImportProject project("RunnerFail");
    project.AddFolder("Share", "files/share", true, true);
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    ImportRequest request = project.Request(ImportCommandKind::ImportData);
    request.systems.push_back(UniqueId(0x999));
    ImportRunner runner(pool, queue, project.Document(), project.Stack(), request, project.Table());
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.Start();
    CHECK(watcher.finished);
    CHECK(watcher.result.failed);
    CHECK(watcher.result.SummaryText().find("failed") != std::string::npos);
}

TEST_CASE("Cancel while reading leaves the project unchanged and not dirty")
{
    for (int round = 0; round < 20; ++round)
    {
        TestImportProject project("RunnerCancelRead");
        MakeBigShare(project, 2, 30);
        project.Save();
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 2);
        ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
        Watcher watcher;
        runner.Finished.Connect(&watcher, &Watcher::OnFinished);
        runner.Start();
        runner.Cancel();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CHECK(watcher.finishedCount == 1);
        CHECK(watcher.result.cancelled);
        CHECK(project.GameCount("snes") == 0);
        CHECK_FALSE(project.Document().IsDirty());
        CHECK(project.Stack().Count() == 0);
    }
}

TEST_CASE("Cancel while applying undoes what was applied")
{
    for (int round = 0; round < 20; ++round)
    {
        TestImportProject project("RunnerCancelApply");
        MakeBigShare(project, 1, 40);
        project.Save();
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 2);
        ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
        runner.SetSliceBudget(std::chrono::milliseconds(0));
        Watcher watcher;
        runner.Finished.Connect(&watcher, &Watcher::OnFinished);
        runner.Start();
        // Run until a few games are in, then cancel.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (project.GameCount("snes") < 5 && !watcher.finished && std::chrono::steady_clock::now() < deadline)
            queue.Drain();
        REQUIRE_FALSE(watcher.finished);
        CHECK(project.GameCount("snes") >= 5);
        runner.Cancel();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CHECK(watcher.result.cancelled);
        CHECK(project.GameCount("snes") == 0);
        CHECK_FALSE(project.Document().IsDirty());
        CHECK(project.Stack().Count() == 0);
    }
}

TEST_CASE("Destroying the runner at any time is safe")
{
    for (int round = 0; round < 20; ++round)
    {
        TestImportProject project("RunnerDestroy");
        MakeBigShare(project, 1, 30);
        GDMainThreadQueue queue;
        GDWorkerPool pool(queue, 2);
        {
            ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
            runner.SetSliceBudget(std::chrono::milliseconds(0));
            runner.Start();
            for (int i = 0; i < round % 8; ++i)
                queue.Drain();
        }
        pool.Shutdown();
        queue.Drain();
        // Whatever stage it died in, the transaction (if any) was undone.
        CHECK(project.Stack().Count() == 0);
    }
}

TEST_CASE("The runner reports the sources that could not be opened")
{
    TestImportProject project("RunnerProblem");
    MakeBigShare(project, 1, 3);
    project.AddFolder("Missing", "files/missing", true, true);
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK(watcher.result.applied.created == 3);
    REQUIRE(watcher.result.problems.size() == 1);
    CHECK(watcher.result.problems[0].source == "Missing");
}

namespace
{

// Two games with ROM files of known content in the folder source, one with all hashes already, one in an arcade system.
void MakeHashProject(TestImportProject& project, RetroFolderSource*& source)
{
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "Hash Me.sfc", "abc");
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / "Known.sfc", "xyz");
    TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "mame" / "puckman.zip", "not really a zip");
    source = project.AddFolder("Share", "files/share", true, true);
    RetroSystem* snes = project.AddSystem("snes");
    RetroSystem* mame = project.AddSystem("mame");
    RetroGame* hashMe = project.AddGame(snes, "Hash Me", "./Hash Me.sfc");
    hashMe->SetSourceForRomRef(ObjectRef{source->Id(), nullptr});
    RetroGame* known = project.AddGame(snes, "Known", "./Known.sfc");
    known->SetSourceForRomRef(ObjectRef{source->Id(), nullptr});
    known->SetCrc32("11111111");
    known->SetMd5("22222222222222222222222222222222");
    known->SetSha1("3333333333333333333333333333333333333333");
    RetroGame* noSource = project.AddGame(snes, "No Source", "./Nothing.sfc");
    (void)noSource;
    RetroGame* arcade = project.AddGame(mame, "Pac", "./puckman.zip");
    arcade->SetSourceForRomRef(ObjectRef{source->Id(), nullptr});
}

} // namespace

TEST_CASE("Hash Games hashes only what is missing, from sources, in one undo step")
{
    TestImportProject project("HashGames");
    RetroFolderSource* source = nullptr;
    MakeHashProject(project, source);
    project.Save();
    const HashGamesResult result = HashGamesService::Run(project.Document(), project.Stack(), HashGamesRequest{}, project.Table());
    CHECK_FALSE(result.failed);
    CHECK(result.gamesWanted == 1);
    CHECK(result.filesHashed == 1);
    CHECK(result.gamesUpdated == 1);
    CHECK(result.valuesSet == 3);
    RetroGame* hashed = project.Game("snes", "Hash Me");
    // CRC-32, MD5 and SHA-1 of "abc".
    CHECK(hashed->Crc32() == "352441c2");
    CHECK(hashed->Md5() == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(hashed->Sha1() == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(project.Game("snes", "Known")->Crc32() == "11111111");
    CHECK(project.Game("snes", "No Source")->Crc32().empty());
    CHECK(project.Game("mame", "Pac")->Crc32().empty());
    CHECK(project.Stack().Count() == 1);
    CHECK(project.Stack().UndoText().find("Hash Games") != std::string::npos);
    // The index was written into the source folder.
    CHECK(std::filesystem::exists(project.FilesRoot() / "share" / ".retromanager" / "RomIndex.json"));

    project.Stack().Undo();
    CHECK(hashed->Crc32().empty());
    project.Stack().Redo();
    CHECK(hashed->Sha1() == "a9993e364706816aba3e25717850c26c9cd0d89d");

    // Nothing left to hash: no new undo step.
    project.Save();
    const HashGamesResult again = HashGamesService::Run(project.Document(), project.Stack(), HashGamesRequest{}, project.Table());
    CHECK(again.gamesWanted == 0);
    CHECK_FALSE(project.Document().IsDirty());
}

TEST_CASE("Hash Games keeps the index beside the project when writing into sources is off, and can be cancelled")
{
    TestImportProject project("HashGamesIndex");
    RetroFolderSource* source = nullptr;
    MakeHashProject(project, source);
    HashGamesRequest request;
    request.mayWriteIntoSource = false;
    const HashGamesResult result = HashGamesService::Run(project.Document(), project.Stack(), request, project.Table());
    CHECK(result.filesHashed == 1);
    CHECK_FALSE(std::filesystem::exists(project.FilesRoot() / "share" / ".retromanager"));
    CHECK(std::filesystem::exists(project.Root() / ".retromanager" / "RomIndex"));

    TestImportProject cancelled("HashGamesCancel");
    MakeHashProject(cancelled, source);
    cancelled.Save();
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 2);
    HashGamesRunner runner(pool, cancelled.Document(), cancelled.Stack(), HashGamesRequest{}, cancelled.Table());
    bool finished = false;
    struct Receiver : SignalReceiver
    {
        bool* flag = nullptr;
        void OnFinished(const HashGamesResult&) { *flag = true; }
    } receiver;
    receiver.flag = &finished;
    runner.Finished.Connect(&receiver, &Receiver::OnFinished);
    runner.Start();
    runner.Cancel();
    REQUIRE(TestMainThread::DrainUntil(queue, &finished));
    CHECK(runner.Result().cancelled);
    CHECK(cancelled.Game("snes", "Hash Me")->Crc32().empty());
    CHECK_FALSE(cancelled.Document().IsDirty());
}

TEST_CASE("Hash Games names a ROM that is not in its source")
{
    TestImportProject project("HashGamesMissing");
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, true);
    std::filesystem::create_directories(project.FilesRoot() / "share" / "roms" / "snes");
    RetroSystem* snes = project.AddSystem("snes");
    RetroGame* game = project.AddGame(snes, "Lost", "./Lost.sfc");
    game->SetSourceForRomRef(ObjectRef{source->Id(), nullptr});
    const HashGamesResult result = HashGamesService::Run(project.Document(), project.Stack(), HashGamesRequest{}, project.Table());
    CHECK(result.valuesSet == 0);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].message.find("not in the source") != std::string::npos);
}
