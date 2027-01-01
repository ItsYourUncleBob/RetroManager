// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <format>
#include <string>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Hashing/HashGamesService.h"
#include "Import/GameFileClassifier.h"
#include "Import/ImportRunner.h"
#include "Import/RomScanner.h"
#include "Support/TestBytes.h"
#include "Support/TestImportProject.h"
#include "Support/TestMainThread.h"
#include "Support/TestShareTree.h"
#include "Support/TestTreeSources.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A listed entry with nothing special about it.
GameFileFacts Listed()
{
    GameFileFacts facts;
    facts.listed = true;
    facts.hasList = true;
    facts.hasDescription = true;
    return facts;
}

// A file the folder scan found beside a list.
GameFileFacts Scanned()
{
    GameFileFacts facts;
    facts.hasList = true;
    return facts;
}

bool Is(const GameFileFacts& facts, GameFileClass fileClass, GameFileReason reason)
{
    const GameFileDecision decision = GameFileClassifier::Classify(facts);
    return decision.fileClass == fileClass && decision.reason == reason;
}

// Made-up machines: two games (one with a parent and a device), a BIOS, a device, a machine that cannot be run.
const std::string MameList = R"(<?xml version="1.0"?>
<mame>
  <machine name="alpha" cloneof="alphaparent" romof="alphaparent"><rom name="a.bin" size="1"/><device_ref name="soundchip"/></machine>
  <machine name="alphaparent" romof="madebios"><rom name="p.bin" size="1"/></machine>
  <machine name="beta"><disk name="beta"/></machine>
  <machine name="madebios" isbios="yes"><rom name="b.bin" size="1"/></machine>
  <machine name="soundchip" isdevice="yes" runnable="no"><rom name="s.bin" size="1"/></machine>
  <machine name="brokenboard" runnable="no"><rom name="x.bin" size="1"/></machine>
</mame>
)";

void SetMameList(TestImportProject& project, const std::string& path)
{
    for (const auto& child : project.Document().Root()->Children())
    {
        if (!dynamic_cast<GamesData*>(child.get()))
            continue;
        for (const auto& inner : child->Children())
        {
            if (auto* config = dynamic_cast<GamesConfig*>(inner.get()))
                config->SetMameListXmlPath(path);
        }
    }
}

TestListEntry Entry(const std::string& file, const std::string& name, const std::string& desc = "A made-up description.")
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    entry.desc = desc;
    return entry;
}

std::filesystem::path Rom(TestImportProject& project, const std::string& system, const std::string& file, const std::string& text = "made-up rom")
{
    const std::filesystem::path path = project.FilesRoot() / "share" / "roms" / system / file;
    TestImportProject::WriteFile(path, text);
    return path;
}

// An arcade folder, a 3DO folder and a Daphne folder, each with a list and additional files.
RetroFolderSource* MakeShare(TestImportProject& project)
{
    const std::filesystem::path share = project.FilesRoot() / "share";
    TestImportProject::WriteGameList(share, "mame",
                                     {Entry("alpha.zip", "Made-up Alpha"), Entry("beta.zip", "Made-up Beta", ""), Entry("madebios.zip", "Made-up Bios"),
                                      Entry("readme.txt", "Made-up Notes")});
    for (const char* file : {"alpha.zip", "beta.zip", "beta/beta.chd", "madebios.zip", "readme.txt", "alphaparent.zip", "soundchip.zip", "brokenboard.zip",
                             "gamma.zip"})
        Rom(project, "mame", file);
    TestImportProject::WriteGameList(share, "3do", {Entry("Saga.m3u", "Made-up Saga"), Entry("Saga (Disc 1).iso", "Saga One")});
    Rom(project, "3do", "Saga.m3u", "Saga (Disc 1).iso\nSaga (Disc 2).iso\n");
    Rom(project, "3do", "Saga (Disc 1).iso");
    Rom(project, "3do", "Saga (Disc 2).iso");
    Rom(project, "3do", "Other.m3u", "Other (Disc 1).iso\n");
    Rom(project, "3do", "Other (Disc 1).iso");
    TestImportProject::WriteGameList(share, "daphne", {Entry("lair.daphne", "Made-up Lair")});
    Rom(project, "daphne", "lair.daphne/lair.txt");
    Rom(project, "daphne", "roms/lair.zip");
    Rom(project, "daphne", "cave.daphne/cave.txt");
    Rom(project, "daphne", "roms/cave.zip");
    TestImportProject::WriteText(project.Root() / "mame.xml", MameList);
    SetMameList(project, "mame.xml");
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("mame");
    project.AddSystem("3do");
    project.AddSystem("daphne");
    return source;
}

const GameFileTally* TallyOf(const ImportResult& result, GameFileReason reason)
{
    for (const GameFileTally& tally : result.fileTallies)
    {
        if (tally.reason == reason)
            return &tally;
    }
    return nullptr;
}

std::size_t CountOf(const ImportResult& result, GameFileReason reason)
{
    const GameFileTally* tally = TallyOf(result, reason);
    return tally == nullptr ? 0 : tally->count;
}

void CheckShareImport(TestImportProject& project, const ImportResult& result)
{
    CHECK(result.problems.empty());
    CHECK(project.GameCount("mame") == 3); // alpha, beta, gamma
    CHECK(project.Game("mame", "Made-up Alpha") != nullptr);
    CHECK(project.Game("mame", "Made-up Beta") != nullptr);
    CHECK(project.Game("mame", "gamma") != nullptr);
    CHECK(project.GameCount("3do") == 2);
    CHECK(project.Game("3do", "Made-up Saga") != nullptr);
    CHECK(project.Game("3do", "Other") != nullptr);
    CHECK(project.GameCount("daphne") == 2);
    CHECK(project.Game("daphne", "Made-up Lair") != nullptr);
    CHECK(project.Game("daphne", "cave") != nullptr);
    CHECK(CountOf(result, GameFileReason::NonGameSet) == 3);        // madebios, soundchip, brokenboard
    CHECK(CountOf(result, GameFileReason::NamedByPlaylist) == 3);   // Saga 1 and 2, Other 1
    CHECK(CountOf(result, GameFileReason::InSetFolder) == 1);       // beta/beta.chd
    CHECK(CountOf(result, GameFileReason::DaphneCompanion) == 2);   // roms/lair.zip, roms/cave.zip
    CHECK(CountOf(result, GameFileReason::NonGameFileType) == 1);   // readme.txt
    CHECK(CountOf(result, GameFileReason::NeededBySet) == 1);       // alphaparent
    CHECK(CountOf(result, GameFileReason::Unsure) == 1);            // beta
    const std::string summary = result.SummaryText();
    CHECK(summary.find("not imported, in the folder of an arcade set: 1 (beta)") != std::string::npos);
    CHECK(summary.find("imported as unsure: no description: 1 (Made-up Beta)") != std::string::npos);
}

} // namespace

TEST_CASE("Classifier: a set the MAME list calls no game is none, listed or not")
{
    GameFileFacts listed = Listed();
    listed.nonGameSet = true;
    listed.listIsComplete = true;
    CHECK(Is(listed, GameFileClass::NotAGame, GameFileReason::NonGameSet));
    GameFileFacts scanned = Scanned();
    scanned.nonGameSet = true;
    CHECK(Is(scanned, GameFileClass::NotAGame, GameFileReason::NonGameSet));
}

TEST_CASE("Classifier: playlist members and companion files are parts; listed ones only when their owner is listed too")
{
    GameFileFacts listed = Listed();
    listed.namedByPlaylist = true;
    CHECK(Is(listed, GameFileClass::Game, GameFileReason::Game));
    listed.playlistListed = true;
    CHECK(Is(listed, GameFileClass::PartOfGame, GameFileReason::NamedByPlaylist));
    GameFileFacts scanned = Scanned();
    scanned.namedByPlaylist = true;
    CHECK(Is(scanned, GameFileClass::PartOfGame, GameFileReason::NamedByPlaylist));

    for (const bool daphne : {false, true})
    {
        const GameFileReason reason = daphne ? GameFileReason::DaphneCompanion : GameFileReason::InSetFolder;
        GameFileFacts companion = Listed();
        (daphne ? companion.daphneCompanion : companion.inSetFolder) = true;
        CHECK(Is(companion, GameFileClass::Game, GameFileReason::Game));
        companion.ownerListed = true;
        CHECK(Is(companion, GameFileClass::PartOfGame, reason));
        GameFileFacts found = Scanned();
        (daphne ? found.daphneCompanion : found.inSetFolder) = true;
        CHECK(Is(found, GameFileClass::PartOfGame, reason));
    }
}

TEST_CASE("Classifier: documents, pictures, videos and saves are no games unless the system uses the type")
{
    const std::vector<std::string> extensions = {".zip", ".md"};
    for (const char* path : {"./a.txt", "./a.PDF", "./x/a.png", "./a.mp4", "./a.srm", "./a.state", "./a.state12"})
    {
        INFO(path);
        CHECK(GameFileClassifier::IsNonGameFileType(path, extensions));
    }
    for (const char* path : {"./a.zip", "./a.md", "./a.sfc", "./a.stateful", "./Folder Game", "./.txt", "./a.m3u"})
    {
        INFO(path);
        CHECK_FALSE(GameFileClassifier::IsNonGameFileType(path, extensions));
    }
    CHECK_FALSE(GameFileClassifier::IsNonGameFileType("./a.txt", {".txt"}));

    GameFileFacts listed = Listed();
    listed.nonGameFileType = true;
    listed.listIsComplete = true;
    CHECK(Is(listed, GameFileClass::NotAGame, GameFileReason::NonGameFileType));
}

TEST_CASE("Classifier: a needed set, a complete list and a missing description")
{
    GameFileFacts needed = Scanned();
    needed.neededByListedSet = true;
    CHECK(Is(needed, GameFileClass::NotAGame, GameFileReason::NeededBySet));
    GameFileFacts listedNeeded = Listed();
    listedNeeded.neededByListedSet = true;
    CHECK(Is(listedNeeded, GameFileClass::Game, GameFileReason::Game));

    GameFileFacts complete = Scanned();
    CHECK(Is(complete, GameFileClass::Game, GameFileReason::Game));
    complete.listIsComplete = true;
    CHECK(Is(complete, GameFileClass::NotAGame, GameFileReason::NotInCompleteList));
    complete.hasList = false;
    CHECK(Is(complete, GameFileClass::Game, GameFileReason::Game));

    GameFileFacts bare = Listed();
    bare.hasDescription = false;
    CHECK(Is(bare, GameFileClass::Unsure, GameFileReason::Unsure));
    bare.listIsComplete = true;
    CHECK(Is(bare, GameFileClass::Game, GameFileReason::Game));
    bare.skipWithoutDescription = true;
    CHECK(Is(bare, GameFileClass::NotAGame, GameFileReason::NoDescription));
    bare.listIsComplete = false;
    CHECK(Is(bare, GameFileClass::NotAGame, GameFileReason::NoDescription));
    GameFileFacts scanned = Scanned();
    scanned.skipWithoutDescription = true;
    CHECK(Is(scanned, GameFileClass::Game, GameFileReason::Game));
}

TEST_CASE("Import tells games from BIOS sets, discs, companion files and documents")
{
    TestImportProject project("GameFiles");
    MakeShare(project);
    project.Save();
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CheckShareImport(project, result);

    // A second identical import changes nothing.
    project.Save();
    const std::size_t commands = project.Stack().Count();
    const ImportResult again = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(again.applied.created == 0);
    CHECK(again.applied.updated == 0);
    CHECK(again.applied.excluded == 0);
    CHECK(project.Stack().Count() == commands);
    CHECK_FALSE(project.Document().IsDirty());
}

TEST_CASE("The runner reads the MAME list and imports the same games")
{
    TestImportProject project("GameFilesRunner");
    MakeShare(project);
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue, 4);
    ImportRunner runner(pool, queue, project.Document(), project.Stack(), project.Request(ImportCommandKind::ImportData), project.Table());
    struct Receiver : SignalReceiver
    {
        bool finished = false;
        ImportResult result;
        void OnFinished(const ImportResult& value)
        {
            finished = true;
            result = value;
        }
    } receiver;
    runner.Finished.Connect(&receiver, &Receiver::OnFinished);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &receiver.finished));
    CheckShareImport(project, receiver.result);
}

TEST_CASE("Without a MAME list one note says so; a list that cannot be read is one problem; the import goes on")
{
    for (const bool unreadable : {false, true})
    {
        TestImportProject project(unreadable ? "GameFilesBadMame" : "GameFilesNoMame");
        MakeShare(project);
        SetMameList(project, unreadable ? "missing.xml" : "");
        const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
        CHECK(CountOf(result, GameFileReason::NonGameSet) == 0);
        CHECK(CountOf(result, GameFileReason::NeededBySet) == 0);
        CHECK(project.GameCount("mame") == 7);
        CHECK(result.problems.size() == (unreadable ? 1u : 0u));
        std::size_t notes = 0;
        for (const std::string& note : result.notes)
            notes += note.find("MameListXmlPath") != std::string::npos ? 1 : 0;
        CHECK(notes == (unreadable ? 0u : 1u));
    }
}

TEST_CASE("A source whose list is complete imports nothing the list does not name, except where there is no list")
{
    TestImportProject project("GameFilesComplete");
    RetroFolderSource* source = MakeShare(project);
    source->SetGameListIsComplete(true);
    source->SetSkipEntriesWithoutDescription(true);
    Rom(project, "snes", "No List.sfc");
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(project.GameCount("mame") == 1); // alpha: beta has no description
    CHECK(project.GameCount("3do") == 1);
    CHECK(project.GameCount("daphne") == 1);
    CHECK(project.GameCount("snes") == 1);
    CHECK(CountOf(result, GameFileReason::NoDescription) == 1);
    CHECK(CountOf(result, GameFileReason::NotInCompleteList) == 3); // gamma, Other.m3u, cave.daphne
}

TEST_CASE("A game of the project is kept under its ROM path whatever the checks say; a rejected file matches no other game")
{
    TestImportProject project("GameFilesExisting");
    RetroFolderSource* source = MakeShare(project);
    source->SetGameListIsComplete(true);
    RetroSystem* mame = project.System("mame");
    RetroSystem* threeDo = project.System("3do");
    project.AddGame(mame, "My Bios", "./madebios.zip");
    project.AddGame(threeDo, "My Disc", "./Saga (Disc 2).iso");
    // Named like the unlisted gamma.zip: the rejected file must not take it over.
    project.AddGame(mame, "gamma", "./elsewhere.zip", false);

    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.excluded == 0);
    bool bios = false;
    bool disc = false;
    for (const auto& child : mame->Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        bios = bios || (game->RomPath() == "./madebios.zip" && game->IsIncluded());
        if (game->Name() == "gamma")
            CHECK(game->RomPath() == "./elsewhere.zip");
    }
    for (const auto& child : threeDo->Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        disc = disc || (game->RomPath() == "./Saga (Disc 2).iso" && game->IsIncluded());
    }
    CHECK(bios);
    CHECK(disc);

    // Prune Missing Games only looks at whether the file is there.
    const ImportResult pruned = project.Run(project.Request(ImportCommandKind::PruneMissingGames));
    CHECK(pruned.applied.excluded == 0);
}

TEST_CASE("Compute Hashes skips games with an MD5 and playlists, and leaves a protected source untouched")
{
    TestImportProject project("GameFilesHash");
    Rom(project, "3do", "Saga.m3u", "Saga.iso\n");
    Rom(project, "3do", "Saga.iso", "abc");
    Rom(project, "3do", "Known.iso", "xyz");
    RetroFolderSource* source = project.AddFolder("Share", "files/share", true, true);
    source->SetNeverWriteIntoSource(true);
    RetroSystem* threeDo = project.AddSystem("3do");
    for (const char* file : {"Saga.m3u", "Saga.iso", "Known.iso"})
        project.AddGame(threeDo, file, std::string("./") + file)->SetSourceForRomRef(ObjectRef{source->Id(), nullptr});
    project.Game("3do", "Known.iso")->SetMd5("22222222222222222222222222222222");

    const HashGamesResult result = HashGamesService::Run(project.Document(), project.Stack(), HashGamesRequest{}, project.Table());
    CHECK(result.gamesWanted == 1);
    CHECK(result.playlistsSkipped == 1);
    CHECK(result.valuesSet == 3);
    CHECK(result.SummaryText().find("1 playlist(s)") != std::string::npos);
    CHECK(project.Game("3do", "Known.iso")->Sha1().empty());
    CHECK(project.Game("3do", "Saga.m3u")->Md5().empty());
    CHECK_FALSE(std::filesystem::exists(project.FilesRoot() / "share" / ".retromanager"));
    CHECK(std::filesystem::exists(project.Root() / ".retromanager" / "RomIndex"));
}

TEST_CASE("The scan reads track lists of any type, keeps a .daphne folder as a game and links listed names as written")
{
    TestShareTree tree;
    tree.AddDirectory("/roms");
    tree.AddDirectory("/roms/disc");
    tree.AddDirectory("/roms/disc/lair.daphne");
    tree.AddFile("/roms/disc/lair.daphne/inside.bin", TestBytes::FromText("x"));
    tree.AddFile("/roms/disc/Game.gdi", TestBytes::FromText("2\n1 0 4 2352 track01.bin 0\n2 600 0 2352 \"track 02.raw\" 0\n"));
    tree.AddFile("/roms/disc/track01.bin", TestBytes::FromText("x"));
    tree.AddFile("/roms/disc/track 02.raw", TestBytes::FromText("x"));
    tree.AddFile("/roms/disc/Set.m3u", TestBytes::FromText("Game.gdi\n"));
    TestTreeSources sources("ScanTracks", tree);
    RetroSystemInfo system;
    system.id = "disc";
    system.extensions = {".bin", ".daphne"};
    const auto scan = RomScanner::Scan(*sources.OpenFolder(), system);
    REQUIRE(scan.has_value());
    std::vector<std::string> roms;
    for (const RomCandidate& rom : scan->roms)
        roms.push_back(rom.relativePath);
    // The gdi stands for its track, the m3u for the gdi.
    CHECK(roms == std::vector<std::string>{"lair.daphne", "Set.m3u"});
    CHECK(scan->parts.size() == 2);
    CHECK(scan->playlistLinks.size() == 3);
}
