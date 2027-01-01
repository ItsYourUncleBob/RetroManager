// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <string>
#include <vector>

#include "Import/FolderSkipList.h"
#include "Import/PlaylistParser.h"
#include "Import/RomScanner.h"
#include "Sources/ShareFolder.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestShareTree.h"
#include "Support/TestTreeSources.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

RetroSystemInfo System(const std::string& id, std::vector<std::string> extensions)
{
    RetroSystemInfo system;
    system.id = id;
    system.extensions = std::move(extensions);
    return system;
}

void Add(TestShareTree& tree, const std::string& path, std::size_t size = 10)
{
    tree.AddFile(path, TestBytes::Pattern(size, static_cast<std::uint32_t>(path.size())));
}

TestShareTree MakeTree()
{
    TestShareTree tree;
    Add(tree, "/roms/snes/Game One.sfc", 100);
    Add(tree, "/roms/snes/game two.SFC", 200);
    Add(tree, "/roms/snes/Game Three.smc", 300);
    Add(tree, "/roms/snes/Packed.ZIP", 50);
    Add(tree, "/roms/snes/notes.txt");
    Add(tree, "/roms/snes/noextension");
    Add(tree, "/roms/snes/.hidden.sfc");
    tree.AddFile("/roms/snes/gamelist.xml", TestBytes::FromText("<gameList/>"));
    Add(tree, "/roms/snes/Disc Game/Disc Game.sfc", 400);
    Add(tree, "/roms/snes/Disc Game/readme.txt");
    Add(tree, "/roms/snes/media/Skipped One.sfc");
    Add(tree, "/roms/snes/Images/Skipped Two.sfc");
    Add(tree, "/roms/snes/videos/Skipped Three.sfc");
    Add(tree, "/roms/snes/manuals/Skipped Four.sfc");
    Add(tree, "/roms/snes/downloaded_images/Skipped Five.sfc");
    Add(tree, "/roms/snes/.retromanager/Skipped Six.sfc");
    Add(tree, "/roms/snes/a/b/c/d/Depth Four.sfc", 500);
    Add(tree, "/roms/snes/a/b/c/d/e/Depth Five.sfc", 600);

    // PlayStation-like: cue and bin, m3u and discs.
    Add(tree, "/roms/psx/Alpha (Track 1).bin", 1000);
    Add(tree, "/roms/psx/Alpha (Track 2).bin", 1000);
    Add(tree, "/roms/psx/Beta/Beta (Disc 1).chd", 3000);
    Add(tree, "/roms/psx/Beta/Beta (Disc 2).chd", 3000);
    Add(tree, "/roms/psx/Gamma.bin", 700);
    Add(tree, "/roms/psx/delta.BIN", 800);
    Add(tree, "/roms/psx/Epsilon.chd", 900);
    tree.AddFile("/roms/psx/Alpha.cue", TestBytes::FromText("FILE \"Alpha (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\nFILE \"Alpha (Track 2).bin\" BINARY\n"));
    tree.AddFile("/roms/psx/Beta/Beta.m3u", TestBytes::FromText("#EXTM3U\nBeta (Disc 1).chd\r\n\nBeta (Disc 2).chd\n"));
    tree.AddFile("/roms/psx/Delta.cue", TestBytes::FromText("FILE \"DELTA.bin\" BINARY\n"));
    tree.AddDirectory("/roms/gba");
    return tree;
}

std::vector<std::string> Paths(const RomScanResult& scan)
{
    std::vector<std::string> paths;
    for (const RomCandidate& rom : scan.roms)
        paths.push_back(rom.relativePath);
    return paths;
}

const RomCandidate* FindRom(const RomScanResult& scan, const std::string& relativePath)
{
    for (const RomCandidate& rom : scan.roms)
    {
        if (rom.relativePath == relativePath)
            return &rom;
    }
    return nullptr;
}

} // namespace

TEST_CASE("the scan lists files by the system's extensions, case-insensitively, and recurses with a depth limit")
{
    TestTreeSources sources("ScanBasic", MakeTree());
    const RetroSystemInfo snes = System("snes", {".sfc", ".smc", ".zip"});
    const auto source = sources.OpenFolder();
    const auto scan = RomScanner::Scan(*source, snes);
    REQUIRE_MESSAGE(scan.has_value(), scan.error().ToString());
    CHECK(scan->directoryExists);
    CHECK(scan->systemDirectory == "/roms/snes");
    const std::vector<std::string> expected = {"a/b/c/d/Depth Four.sfc", "Disc Game/Disc Game.sfc", "Game One.sfc", "Game Three.smc", "game two.SFC", "Packed.ZIP"};
    CHECK(Paths(*scan) == expected);

    const RomCandidate* one = FindRom(*scan, "Game One.sfc");
    REQUIRE(one != nullptr);
    CHECK(one->size == 100);
    CHECK(one->defaultName == "Game One");
    CHECK(one->sharePath == "/roms/snes/Game One.sfc");
    CHECK(one->modifiedTime > 1000000000);
    CHECK(FindRom(*scan, "Disc Game/Disc Game.sfc")->defaultName == "Disc Game");
    CHECK(FindRom(*scan, "Packed.ZIP")->defaultName == "Packed");

    RomScanOptions shallow;
    shallow.maxDepth = 0;
    const auto top = RomScanner::Scan(*source, snes, {}, shallow);
    REQUIRE(top.has_value());
    CHECK(Paths(*top) == std::vector<std::string>{"Game One.sfc", "Game Three.smc", "game two.SFC", "Packed.ZIP"});
    RomScanOptions deep;
    deep.maxDepth = 5;
    CHECK(RomScanner::Scan(*source, snes, {}, deep)->roms.size() == 7);
}

TEST_CASE("hidden files, media folders and the gamelist are skipped, and the gamelist is flagged")
{
    TestTreeSources sources("ScanSkips", MakeTree());
    const RetroSystemInfo snes = System("snes", {".sfc", ".smc", ".zip", ".xml"});
    const auto scan = RomScanner::Scan(*sources.OpenFolder(), snes);
    REQUIRE(scan.has_value());
    for (const RomCandidate& rom : scan->roms)
    {
        INFO(rom.relativePath);
        CHECK(rom.relativePath.find("Skipped") == std::string::npos);
        CHECK(rom.relativePath.find(".hidden") == std::string::npos);
        CHECK(rom.relativePath != "gamelist.xml");
    }
    CHECK(scan->hasGameList);
    CHECK(scan->gameListPath == "/roms/snes/gamelist.xml");

    RomScanOptions listOnly;
    listOnly.scanWhenGameListExists = false;
    const auto flagged = RomScanner::Scan(*sources.OpenFolder(), snes, {}, listOnly);
    REQUIRE(flagged.has_value());
    CHECK(flagged->hasGameList);
    CHECK(flagged->roms.empty());

    const auto psx = RomScanner::Scan(*sources.OpenFolder(), System("psx", {".cue"}));
    REQUIRE(psx.has_value());
    CHECK_FALSE(psx->hasGameList);
    CHECK(psx->gameListPath.empty());

    CHECK(FolderSkipList::IsSkippedFolder("Downloaded_Videos"));
    CHECK(FolderSkipList::IsSkippedFolder("MEDIA"));
    CHECK(FolderSkipList::IsSkippedFolder(".git"));
    CHECK_FALSE(FolderSkipList::IsSkippedFolder("Disc Game"));
    CHECK_FALSE(FolderSkipList::IsSkippedFolder("mediaplayer"));
    CHECK(FolderSkipList::IsSkippedFile("GameList.XML"));
    CHECK(FolderSkipList::IsSkippedFile(".DS_Store"));
}

TEST_CASE("an m3u hides the discs it names and a cue hides its bin files")
{
    TestTreeSources sources("ScanPlaylists", MakeTree());
    const auto source = sources.OpenFolder();

    const auto scan = RomScanner::Scan(*source, System("psx", {".cue", ".bin", ".chd", ".m3u"}));
    REQUIRE_MESSAGE(scan.has_value(), scan.error().ToString());
    // Alpha's two tracks, Beta's two discs and Delta's bin (named in another case) are hidden.
    CHECK(Paths(*scan) == std::vector<std::string>{"Alpha.cue", "Beta/Beta.m3u", "Delta.cue", "Epsilon.chd", "Gamma.bin"});
    CHECK(scan->hiddenByPlaylist == 5);

    // Without .m3u in the list the m3u still stands for the discs it names.
    const auto noM3u = RomScanner::Scan(*source, System("psx", {".cue", ".bin", ".chd"}));
    REQUIRE(noM3u.has_value());
    CHECK(Paths(*noM3u) == std::vector<std::string>{"Alpha.cue", "Beta/Beta.m3u", "Delta.cue", "Epsilon.chd", "Gamma.bin"});
    CHECK(noM3u->hiddenByPlaylist == 5);
    CHECK(noM3u->parts.size() == 5);

    // The same for a cue: it is read and stands for its tracks. An m3u that names no candidate is none itself.
    const auto noCue = RomScanner::Scan(*source, System("psx", {".bin"}));
    REQUIRE(noCue.has_value());
    CHECK(Paths(*noCue) == std::vector<std::string>{"Alpha.cue", "Delta.cue", "Gamma.bin"});
    CHECK(noCue->hiddenByPlaylist == 3);
    // Who names what is known whatever the types are.
    CHECK(noCue->playlistLinks.size() == 5);
}

TEST_CASE("playlist files are parsed")
{
    const std::vector<std::string> m3u = PlaylistParser::ParseM3u("\xEF\xBB\xBF#EXTM3U\r\n  Disc 1.chd  \r\n\r\nsub\\Disc 2.chd\n# comment\n");
    CHECK(m3u == std::vector<std::string>{"Disc 1.chd", "sub/Disc 2.chd"});
    const std::vector<std::string> cue = PlaylistParser::ParseCue("REM x\nFILE \"A B.bin\" BINARY\n  TRACK 01\nfile plain.bin BINARY\nFILE \"my game.wav\" WAVE\nFILE spaced name.bin BINARY\n");
    CHECK(cue == std::vector<std::string>{"A B.bin", "plain.bin", "my game.wav", "spaced name.bin"});
    CHECK(PlaylistParser::ParseCue("").empty());
}

TEST_CASE("a folder and an image with the same tree give the same scan")
{
    TestTreeSources sources("ScanBothKinds", MakeTree());
    const RetroSystemInfo snes = System("snes", {".sfc", ".smc", ".zip"});
    const RetroSystemInfo psx = System("psx", {".cue", ".bin", ".chd", ".m3u"});
    for (const RetroSystemInfo& system : {snes, psx})
    {
        INFO(system.id);
        const auto folder = RomScanner::Scan(*sources.OpenFolder(), system);
        const auto image = RomScanner::Scan(*sources.OpenImage(), system);
        REQUIRE(folder.has_value());
        REQUIRE_MESSAGE(image.has_value(), image.error().ToString());
        REQUIRE(folder->roms.size() == image->roms.size());
        CHECK(folder->hasGameList == image->hasGameList);
        CHECK(folder->hiddenByPlaylist == image->hiddenByPlaylist);
        for (std::size_t i = 0; i < folder->roms.size(); ++i)
        {
            CHECK(folder->roms[i].relativePath == image->roms[i].relativePath);
            CHECK(folder->roms[i].sharePath == image->roms[i].sharePath);
            CHECK(folder->roms[i].size == image->roms[i].size);
            CHECK(folder->roms[i].defaultName == image->roms[i].defaultName);
        }
    }
}

TEST_CASE("a folder with the layout <root>/<system> and the folder map")
{
    TestFolder folder("ScanFlat");
    TestShareTree tree;
    Add(tree, "/roms/snes/Game One.sfc", 11);
    Add(tree, "/roms/Super Nintendo Games/Other.sfc", 22);
    tree.WriteToFolder(folder.Path(), "/roms");
    auto share = ShareFolder::Open(folder.Path());
    REQUIRE(share.has_value());
    const RetroSystemInfo snes = System("snes", {".sfc"});

    const auto flat = RomScanner::Scan(**share, snes);
    REQUIRE(flat.has_value());
    CHECK(flat->systemDirectory == "/snes");
    CHECK(Paths(*flat) == std::vector<std::string>{"Game One.sfc"});

    // The same system in a folder with another name: one place decides.
    SystemFolderMap map;
    map.SetFolderName("snes", "Super Nintendo Games");
    const auto mapped = RomScanner::Scan(**share, snes, map);
    REQUIRE(mapped.has_value());
    CHECK(mapped->systemDirectory == "/Super Nintendo Games");
    CHECK(Paths(*mapped) == std::vector<std::string>{"Other.sfc"});
    CHECK(map.DirectoryFor(**share, "nes") == "/nes");
}

TEST_CASE("a missing system folder is an empty result, an empty one too, and a cancelled scan is an Error")
{
    TestTreeSources sources("ScanEmpty", MakeTree());
    const auto source = sources.OpenFolder();
    const auto missing = RomScanner::Scan(*source, System("nes", {".nes"}));
    REQUIRE(missing.has_value());
    CHECK_FALSE(missing->directoryExists);
    CHECK(missing->roms.empty());
    const auto empty = RomScanner::Scan(*source, System("gba", {".gba"}));
    REQUIRE(empty.has_value());
    CHECK(empty->directoryExists);
    CHECK(empty->roms.empty());

    const std::atomic<bool> cancel {true};
    const auto cancelled = RomScanner::Scan(*source, System("snes", {".sfc"}), {}, {}, &cancel);
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error().Message().find("cancelled") != std::string_view::npos);
}
