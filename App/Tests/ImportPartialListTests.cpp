// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Import/ImportService.h"
#include "Support/TestBytes.h"
#include "Support/TestImportProject.h"
#include "Support/TestShareTree.h"
#include "Support/TestTreeSources.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Adds a file and the folders above it that the tree does not have yet.
void Put(TestShareTree& tree, const std::string& path, const std::string& text)
{
    for (std::size_t slash = path.find('/', 1); slash != std::string::npos; slash = path.find('/', slash + 1))
    {
        const std::string folder = path.substr(0, slash);
        if (tree.Find(folder) == nullptr)
            tree.AddDirectory(folder);
    }
    tree.AddFile(path, TestBytes::FromText(text));
}

TestListEntry Entry(const std::string& file, const std::string& name)
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    return entry;
}

// A stock game list that mentions one game, a system folder that holds more ROMs, and files that are not games.
TestShareTree PartialTree(const std::string& system, const std::vector<TestListEntry>& list, const std::vector<std::string>& romFiles)
{
    TestShareTree tree;
    Put(tree, "/roms/" + system + "/gamelist.xml", TestImportProject::GameListXml(list));
    for (const std::string& file : romFiles)
        Put(tree, "/roms/" + system + "/" + file, "made-up rom");
    Put(tree, "/roms/" + system + "/media/Listed.sfc", "not a game: in a media folder");
    Put(tree, "/roms/" + system + "/media/images/Listed.png", "png");
    Put(tree, "/roms/" + system + "/images/Other.sfc", "not a game: in the images folder");
    Put(tree, "/roms/" + system + "/manuals/Listed.pdf", "pdf");
    Put(tree, "/roms/" + system + "/videos/Listed.mp4", "mp4");
    Put(tree, "/roms/" + system + "/notes.txt", "text");
    return tree;
}

TestListEntry ListedQuest()
{
    TestListEntry quest = Entry("Listed.sfc", "Example Listed");
    quest.developer = "Made Up Works";
    return quest;
}

void CheckPartialImport(TestImportProject& project, const ImportResult& result)
{
    CHECK(result.problems.empty());
    CHECK(result.applied.created == 4);
    CHECK(result.SummaryText().find("1 ROM(s) from the game list, 3 more found by scanning the folder") != std::string::npos);
    REQUIRE(project.GameCount("snes") == 4);
    RetroGame* listed = project.Game("snes", "Example Listed");
    REQUIRE(listed != nullptr);
    CHECK(listed->RomPath() == "./Listed.sfc");
    CHECK(listed->Developer() == "Made Up Works");
    CHECK(listed->Description() == "A made-up description.");
    for (const std::string name : {"Alpha Quest", "Beta Race", "Sub Folder Game"})
    {
        RetroGame* game = project.Game("snes", name);
        REQUIRE_MESSAGE(game != nullptr, name);
        CHECK(game->Description().empty());
        CHECK(game->Developer().empty());
    }
    CHECK(project.Game("snes", "Alpha Quest")->RomPath() == "./Alpha Quest.sfc");
    CHECK(project.Game("snes", "Sub Folder Game")->RomPath() == "./Sorted/Sub Folder Game.sfc");
    // Nothing from the media folders or the non-ROM files.
    CHECK(project.Game("snes", "Other") == nullptr);
    CHECK(project.Game("snes", "notes") == nullptr);
}

const std::vector<std::string> PartialRoms = {"Listed.sfc", "Alpha Quest.sfc", "Beta Race.SFC", "Sorted/Sub Folder Game.sfc"};

} // namespace

TEST_CASE("A game list that mentions one game does not hide the other ROMs of a disk image")
{
    TestImportProject project("PartialImage");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    TestTreeSources images("PartialImageSource", tree);
    project.AddImage("Image", images.ImagePath().string(), true, true);
    project.AddSystem("snes");
    CheckPartialImport(project, project.Run(project.Request(ImportCommandKind::ImportData)));
}

TEST_CASE("A game list that mentions one game does not hide the other ROMs of a folder")
{
    TestImportProject project("PartialFolder");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("snes");
    CheckPartialImport(project, project.Run(project.Request(ImportCommandKind::ImportData)));
}

TEST_CASE("A ROM that a game list covers is not added twice: ./ and backslashes are ignored, case is not")
{
    TestImportProject project("PartialCovers");
    TestListEntry a = Entry("Alpha.sfc", "Listed Alpha");
    a.path = "Alpha.sfc"; // no ./
    TestListEntry b = Entry("Sorted/Beta.sfc", "Listed Beta");
    b.path = ".\\Sorted\\Beta.sfc"; // backslashes
    TestListEntry c = Entry("Gamma.sfc", "Listed Gamma");
    TestShareTree tree = PartialTree("snes", {a, b, c}, {"Alpha.sfc", "Sorted/Beta.sfc", "Gamma.sfc", "gamma.sfc"});
    TestTreeSources images("PartialCoversSource", tree);
    project.AddImage("Image", images.ImagePath().string(), true, true);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    // The three listed ones, plus "gamma.sfc" which differs from the listed "Gamma.sfc" only by case (a different file on an image).
    CHECK(project.Game("snes", "Listed Alpha") != nullptr);
    CHECK(project.Game("snes", "Listed Beta") != nullptr);
    CHECK(project.Game("snes", "Listed Gamma") != nullptr);
    CHECK(project.Game("snes", "Alpha") == nullptr);
    CHECK(project.Game("snes", "Beta") == nullptr);
    CHECK(project.Game("snes", "Gamma") == nullptr);
    CHECK(project.Game("snes", "gamma") != nullptr);
    CHECK(project.Game("snes", "Other") == nullptr); // images/Other.sfc is not a game
    CHECK(result.applied.created == 4);
}

TEST_CASE("A listed folder game keeps the ROMs inside it from becoming games of their own")
{
    TestImportProject project("PartialFolderGame");
    TestListEntry folderGame = Entry("Folder Game", "Listed Folder Game");
    TestShareTree tree = PartialTree("snes", {folderGame}, {"Folder Game/Inner One.sfc", "Folder Game/Inner Two.sfc", "Loose.sfc"});
    TestTreeSources images("PartialFolderGameSource", tree);
    project.AddImage("Image", images.ImagePath().string(), true, true);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(project.Game("snes", "Listed Folder Game") != nullptr);
    CHECK(project.Game("snes", "Loose") != nullptr);
    CHECK(project.Game("snes", "Inner One") == nullptr);
    CHECK(project.Game("snes", "Inner Two") == nullptr);
    CHECK(result.applied.created == 2);
}

TEST_CASE("Listed playlists keep their discs and tracks from becoming games of their own")
{
    TestImportProject project("PartialPlaylists");
    TestShareTree tree;
    Put(tree, "/roms/ps2/gamelist.xml", TestImportProject::GameListXml({Entry("Beta/Beta.m3u", "Listed Beta"), Entry("Alpha.cue", "Listed Alpha")}));
    Put(tree, "/roms/ps2/Beta/Beta.m3u", "#EXTM3U\nBeta (Disc 1).chd\nBeta (Disc 2).chd\n");
    Put(tree, "/roms/ps2/Beta/Beta (Disc 1).chd", "disc");
    Put(tree, "/roms/ps2/Beta/Beta (Disc 2).chd", "disc");
    Put(tree, "/roms/ps2/Alpha.cue", "FILE \"Alpha (Track 1).bin\" BINARY\nFILE \"Alpha (Track 2).bin\" BINARY\n");
    Put(tree, "/roms/ps2/Alpha (Track 1).bin", "track");
    Put(tree, "/roms/ps2/Alpha (Track 2).bin", "track");
    Put(tree, "/roms/ps2/Zed.chd", "disc");
    // A playlist the list does not mention is found by the scan and folds its discs in, as in a folder without a list.
    Put(tree, "/roms/ps2/Gamma.m3u", "Gamma 1.chd\nGamma 2.chd\n");
    Put(tree, "/roms/ps2/Gamma 1.chd", "disc");
    Put(tree, "/roms/ps2/Gamma 2.chd", "disc");
    TestTreeSources images("PartialPlaylistsSource", tree);
    project.AddImage("Image", images.ImagePath().string(), true, true);
    project.AddSystem("ps2");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(project.Game("ps2", "Listed Beta") != nullptr);
    CHECK(project.Game("ps2", "Listed Alpha") != nullptr);
    CHECK(project.Game("ps2", "Zed") != nullptr);
    CHECK(project.Game("ps2", "Gamma") != nullptr);
    CHECK(project.GameCount("ps2") == 4);
    CHECK(result.applied.created == 4);
}

TEST_CASE("A source that only supplies metadata is read for its list and not scanned")
{
    TestImportProject project("PartialMetaOnly");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    TestTreeSources images("PartialMetaSource", tree);
    project.AddImage("Image", images.ImagePath().string(), false, true);
    project.AddSystem("snes");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 0);
    CHECK(project.GameCount("snes") == 0);
}

TEST_CASE("A second import of a partly listed folder changes nothing")
{
    TestImportProject project("PartialTwice");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("snes");
    project.Run(project.Request(ImportCommandKind::ImportData));
    project.Save();
    REQUIRE_FALSE(project.Document().IsDirty());
    const std::size_t entries = project.Stack().Count();
    const ImportResult second = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(second.applied.created == 0);
    CHECK(second.applied.updated == 0);
    CHECK(second.applied.excluded == 0);
    CHECK(second.plannedUpdates == 0);
    CHECK_FALSE(project.Document().IsDirty());
    CHECK(project.Stack().Count() == entries);
}

TEST_CASE("A fuller game list that arrives later updates the scanned game instead of adding a second one")
{
    TestImportProject project("PartialLater");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("snes");
    project.Run(project.Request(ImportCommandKind::ImportData));
    REQUIRE(project.GameCount("snes") == 4);
    REQUIRE(project.Game("snes", "Alpha Quest")->Description().empty());

    TestListEntry alpha = Entry("Alpha Quest.sfc", "Alpha Quest");
    alpha.desc = "Now with a description.";
    alpha.developer = "Later Studio";
    TestImportProject::WriteGameList(project.FilesRoot() / "share", "snes", {ListedQuest(), alpha});
    const ImportResult second = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(second.applied.created == 0);
    CHECK(second.applied.updated == 1);
    REQUIRE(project.GameCount("snes") == 4);
    CHECK(project.Game("snes", "Alpha Quest")->Description() == "Now with a description.");
    CHECK(project.Game("snes", "Alpha Quest")->Developer() == "Later Studio");
}

TEST_CASE("Prune Missing Games keeps a game whose ROM is there but not in the game list")
{
    TestImportProject project("PartialPrune");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* system = project.AddSystem("snes");
    RetroGame* present = project.AddGame(system, "Alpha Quest", "./Alpha Quest.sfc");
    RetroGame* listed = project.AddGame(system, "Example Listed", "./Listed.sfc");
    RetroGame* gone = project.AddGame(system, "Gone Game", "./Gone.sfc");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::PruneMissingGames));
    CHECK(result.applied.excluded == 1);
    CHECK(present->IsIncluded());
    CHECK(listed->IsIncluded());
    CHECK_FALSE(gone->IsIncluded());
}

TEST_CASE("Import New Games adds the ROMs a partial list does not mention")
{
    TestImportProject project("PartialNew");
    TestShareTree tree = PartialTree("snes", {ListedQuest()}, PartialRoms);
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    RetroSystem* system = project.AddSystem("snes");
    project.AddGame(system, "Example Listed", "./Listed.sfc");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportNewGames));
    CHECK(result.applied.created == 3);
    CHECK(project.GameCount("snes") == 4);
}

TEST_CASE("A system without ROM extensions still imports what its game list names")
{
    TestImportProject project("PartialNoExtensions");
    TestShareTree tree = PartialTree("mystery", {Entry("Thing.bin", "Listed Thing")}, {"Thing.bin", "Other.bin"});
    tree.WriteToFolder(project.FilesRoot() / "share" / "roms", "/roms");
    project.AddFolder("Share", "files/share", true, true);
    project.AddSystem("mystery");
    const ImportResult result = project.Run(project.Request(ImportCommandKind::ImportData));
    CHECK(result.applied.created == 1);
    CHECK(project.Game("mystery", "Listed Thing") != nullptr);
    CHECK(project.GameCount("mystery") == 1);
}
