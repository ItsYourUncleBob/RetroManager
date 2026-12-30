// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "GameLists/GameListReader.h"
#include "GameLists/SourceGameListReportText.h"
#include "GameLists/SourceGameListRunner.h"
#include "GameLists/SourceGameListSnapshotBuilder.h"
#include "GameLists/SourceGameListWriter.h"
#include "Support/TestFolder.h"
#include "Support/TestImportProject.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

std::string ReadAll(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Puts a read-only file back to normal when the test ends, so that the temporary folder can be removed.
struct WritableAtEnd
{
    fs::path file;
    ~WritableAtEnd()
    {
        std::error_code ec;
        fs::permissions(file, fs::perms::owner_write, fs::perm_options::add, ec);
    }
};

SourceGameListGame MakeGame(const std::string& name, const std::string& rom)
{
    SourceGameListGame game;
    game.values.name = name;
    game.values.romPath = rom;
    game.values.description = "A made-up description.";
    game.values.developer = "Example Works";
    return game;
}

// A source over `root` with one system "snes" that has the ROM files of `games` (empty files) in `root/roms/snes`.
struct Fixture
{
    TestFolder folder{"SourceGameList"};
    SourceGameListSource source;

    Fixture()
    {
        source.name = "Example Share";
        source.location = folder.Path() / "share";
        fs::create_directories(source.location / "roms" / "snes");
        SourceGameListSystem system;
        system.folderName = "snes";
        source.systems.push_back(std::move(system));
    }

    fs::path Dir() const { return source.location / "roms" / "snes"; }
    SourceGameListSystem& System() { return source.systems.front(); }
    void Add(const std::string& name, const std::string& rom, bool createRom = true)
    {
        System().games.push_back(MakeGame(name, rom));
        if (createRom)
            TestImportProject::WriteFile(Dir() / rom.substr(rom.starts_with("./") ? 2 : 0));
    }
    SourceGameListSystemResult Write() { return SourceGameListWriter::Write(source, System()); }
};

} // namespace

TEST_CASE("Write Gamelist To Source: a new gamelist.xml is written, with relative paths and no backup")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    f.Add("Sub Game", "./Sub/Sub Game.sfc");
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Written);
    CHECK(result.gamesWritten == 2);
    CHECK(result.backup == SourceGameListBackup::NoOriginal);
    CHECK_FALSE(fs::exists(f.Dir() / "gamelist.xml.bak"));
    const std::string text = ReadAll(f.Dir() / "gamelist.xml");
    CHECK(text.find("<path>./Example Quest.sfc</path>") != std::string::npos);
    CHECK(text.find("<path>./Sub/Sub Game.sfc</path>") != std::string::npos);
    CHECK(text.find(f.folder.Path().string()) == std::string::npos);
    // No part file is left behind.
    for (const auto& entry : fs::directory_iterator(f.Dir()))
        CHECK(entry.path().extension() != ".tmp");
}

TEST_CASE("Write Gamelist To Source: the written file read by the project's own reader gives the same games")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    f.Add("Sub Game", "Sub/Sub Game.sfc");
    f.System().games[0].values.rating = 0.5f;
    f.System().games[0].values.releaseDate = "19930101T000000";
    f.System().games[1].values.players = "1-2";
    REQUIRE(f.Write().outcome == SourceGameListOutcome::Written);
    const auto list = GameListReader::LoadFile(f.Dir() / "gamelist.xml");
    REQUIRE(list.has_value());
    REQUIRE(list->list.games.size() == 2);
    CHECK(list->problems.empty());
    for (std::size_t i = 0; i < 2; ++i)
    {
        const GameListEntry& entry = list->list.games[i];
        const SourceGameListGame& game = f.System().games[i];
        CHECK(entry.name == game.values.name);
        CHECK(entry.description == game.values.description);
        CHECK(entry.developer == game.values.developer);
    }
    CHECK(list->list.games[0].romPath == "./Example Quest.sfc");
    CHECK(list->list.games[1].romPath == "./Sub/Sub Game.sfc");
    CHECK(list->list.games[0].releaseDate == "19930101T000000");
    CHECK(list->list.games[1].players == "1-2");
}

TEST_CASE("Write Gamelist To Source: a gamelist.xml that is there is replaced after a backup")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    TestImportProject::WriteText(f.Dir() / "gamelist.xml", "<gameList><game><path>./Old.sfc</path><name>Old</name></game></gameList>\n");
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Written);
    CHECK(result.backup == SourceGameListBackup::Made);
    CHECK(ReadAll(f.Dir() / "gamelist.xml.bak") == "<gameList><game><path>./Old.sfc</path><name>Old</name></game></gameList>\n");
    const std::string text = ReadAll(f.Dir() / "gamelist.xml");
    CHECK(text.find("Example Quest") != std::string::npos);
    CHECK(text.find("Old.sfc") == std::string::npos);
}

TEST_CASE("Write Gamelist To Source: a gamelist.xml.bak that is there is never overwritten")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    TestImportProject::WriteText(f.Dir() / "gamelist.xml", "<gameList><game><path>./Second.sfc</path></game></gameList>\n");
    TestImportProject::WriteText(f.Dir() / "gamelist.xml.bak", "the very first original\n");
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Written);
    CHECK(result.backup == SourceGameListBackup::Kept);
    CHECK(ReadAll(f.Dir() / "gamelist.xml.bak") == "the very first original\n");
    CHECK(ReadAll(f.Dir() / "gamelist.xml").find("Example Quest") != std::string::npos);
    // A second write over the second file still keeps the first backup.
    CHECK(f.Write().backup == SourceGameListBackup::Kept);
    CHECK(ReadAll(f.Dir() / "gamelist.xml.bak") == "the very first original\n");
}

TEST_CASE("Write Gamelist To Source: a folder that does not exist is reported and not created")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    SUBCASE("the system folder")
    {
        fs::remove_all(f.Dir());
        const SourceGameListSystemResult result = f.Write();
        CHECK(result.outcome == SourceGameListOutcome::Skipped);
        CHECK(result.reason.find("system folder does not exist") != std::string::npos);
        CHECK_FALSE(fs::exists(f.Dir()));
    }
    SUBCASE("the source folder")
    {
        fs::remove_all(f.source.location);
        const SourceGameListSystemResult result = f.Write();
        CHECK(result.outcome == SourceGameListOutcome::Skipped);
        CHECK(result.reason.find("source folder does not exist") != std::string::npos);
        CHECK_FALSE(fs::exists(f.source.location));
    }
}

TEST_CASE("Write Gamelist To Source: a read-only gamelist.xml is left as it is, and no backup is made")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    const fs::path list = f.Dir() / "gamelist.xml";
    TestImportProject::WriteText(list, "<gameList/>\n");
    WritableAtEnd restore{list};
    std::error_code ec;
    fs::permissions(list, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, ec);
    REQUIRE_FALSE(ec);
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Skipped);
    CHECK(result.reason.find("read-only") != std::string::npos);
    CHECK(ReadAll(list) == "<gameList/>\n");
    CHECK_FALSE(fs::exists(f.Dir() / "gamelist.xml.bak"));
}

TEST_CASE("Write Gamelist To Source: games without a ROM in the folder and media without a file are left out and counted")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    f.Add("Lost Game", "./Lost Game.sfc", false);
    f.Add("No Media", "./No Media.sfc");
    f.System().games[0].values.media[0] = "./media/images/Example Quest.png";
    f.System().games[0].values.media[2] = "./media/marquee/Example Quest.png";
    TestImportProject::WriteFile(f.Dir() / "media" / "images" / "Example Quest.png");
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Written);
    CHECK(result.gamesWritten == 2);
    CHECK(result.gamesWithoutRom == 1);
    CHECK(result.mediaMissing == 1);
    const auto list = GameListReader::LoadFile(f.Dir() / "gamelist.xml");
    REQUIRE(list.has_value());
    REQUIRE(list->list.games.size() == 2);
    CHECK(list->list.games[0].name == "Example Quest");
    CHECK(list->list.games[0].image == "./media/images/Example Quest.png");
    CHECK(list->list.games[0].marquee.empty());
    CHECK(list->list.games[1].name == "No Media");
    CHECK(list->list.games[1].image.empty());
}

TEST_CASE("Write Gamelist To Source: a system whose games have no ROM in the folder is skipped without a file")
{
    Fixture f;
    f.Add("Lost Game", "./Lost Game.sfc", false);
    const SourceGameListSystemResult result = f.Write();
    CHECK(result.outcome == SourceGameListOutcome::Skipped);
    CHECK_FALSE(fs::exists(f.Dir() / "gamelist.xml"));
}

TEST_CASE("Write Gamelist To Source: the runner writes every system, reports, and a cancel leaves the rest unwritten")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    fs::create_directories(f.source.location / "roms" / "nes");
    SourceGameListSystem nes;
    nes.folderName = "nes";
    nes.games.push_back(MakeGame("Block Game", "./Block Game.nes"));
    TestImportProject::WriteFile(f.source.location / "roms" / "nes" / "Block Game.nes");
    f.source.systems.push_back(nes);
    SourceGameListSnapshot snapshot;
    snapshot.sources.push_back(f.source);
    CHECK(snapshot.SystemCount() == 2);
    CHECK(snapshot.GameCount() == 2);

    SUBCASE("all")
    {
        SourceGameListRunner runner(snapshot);
        CHECK(runner.RunAll() == SourceGameListRunner::State::Done);
        CHECK(runner.Report().WrittenSystems() == 2);
        CHECK(runner.Report().GamesWritten() == 2);
        CHECK(runner.Progress() == doctest::Approx(1.0));
        CHECK(fs::exists(f.source.location / "roms" / "nes" / "gamelist.xml"));
        const std::vector<std::string> lines = SourceGameListReportText::Format(runner.Report());
        REQUIRE(lines.size() == 3);
        CHECK(lines[0] == "Write Gamelist To Source: 2 written (2 games), 0 skipped");
        CHECK(lines[1].starts_with("  Example Share / snes: 1 game written to "));
    }
    SUBCASE("cancel after the first system")
    {
        SourceGameListRunner runner(snapshot);
        CHECK(runner.Step() == SourceGameListRunner::State::Running);
        runner.Cancel();
        CHECK(runner.Step() == SourceGameListRunner::State::Cancelled);
        CHECK(runner.Report().cancelled);
        CHECK(runner.Report().WrittenSystems() == 1);
        REQUIRE(runner.Report().systems.size() == 2);
        CHECK(runner.Report().systems[1].outcome == SourceGameListOutcome::Cancelled);
        CHECK_FALSE(fs::exists(f.source.location / "roms" / "nes" / "gamelist.xml"));
        const std::vector<std::string> lines = SourceGameListReportText::Format(runner.Report());
        CHECK(lines[0].find("cancelled") != std::string::npos);
        CHECK(lines.back().starts_with("  skipped: Example Share / nes: cancelled"));
    }
}

TEST_CASE("Write Gamelist To Source: the confirmation says the systems, games, folders and the replacement rule")
{
    Fixture f;
    f.Add("Example Quest", "./Example Quest.sfc");
    SourceGameListSnapshot snapshot;
    snapshot.sources.push_back(f.source);
    const std::string question = SourceGameListReportText::Question(snapshot);
    CHECK(question.find("1 system (1 game)") != std::string::npos);
    CHECK(question.find("Example Share") != std::string::npos);
    CHECK(question.find("snes") != std::string::npos);
    CHECK(question.find("is replaced") != std::string::npos);
    CHECK(question.find("gamelist.xml.bak") != std::string::npos);
}

TEST_CASE("Write Gamelist To Source: the snapshot takes the included games of a folder source, with the media that source holds")
{
    TestImportProject project("SourceGameListSnapshot");
    RetroFolderSource* share = project.AddFolder("Example Share", "files/share", true, true);
    RetroFolderSource* other = project.AddFolder("Other Share", "files/other", true, true);
    RetroImageSource* image = project.AddImage("Example Image", "files/example.img", true, true);
    RetroSystem* snes = project.AddSystem("snes");
    RetroGame* quest = project.AddGame(snes, "Example Quest", "./Example Quest.sfc");
    RetroGame* gone = project.AddGame(snes, "Gone Game", "./Gone Game.sfc", false);
    RetroGame* foreign = project.AddGame(snes, "Other Game", "./Other Game.sfc");
    quest->SetSourceForRomRef({share->Id(), nullptr});
    quest->SetImagePath("./media/images/a.png");
    quest->SetSourceForImagePathRef({share->Id(), nullptr});
    quest->SetMarqueePath("./media/marquee/a.png");
    quest->SetSourceForMarqueePathRef({other->Id(), nullptr});
    gone->SetSourceForRomRef({share->Id(), nullptr});
    foreign->SetSourceForRomRef({other->Id(), nullptr});

    SUBCASE("every folder source")
    {
        const auto snapshot = SourceGameListSnapshotBuilder::Build(project.Document(), {});
        REQUIRE(snapshot.has_value());
        REQUIRE(snapshot->sources.size() == 2);
        CHECK(snapshot->sources[0].name == "Example Share");
        REQUIRE(snapshot->sources[0].systems.size() == 1);
        CHECK(snapshot->sources[0].systems[0].games.size() == 1);
        CHECK(snapshot->sources[0].systems[0].excludedGames == 1);
        const ImportGameValues& values = snapshot->sources[0].systems[0].games[0].values;
        CHECK(values.media[0] == "./media/images/a.png");
        CHECK(values.media[2].empty());
        CHECK(snapshot->sources[1].systems[0].games.size() == 1);
    }
    SUBCASE("one source")
    {
        const auto snapshot = SourceGameListSnapshotBuilder::Build(project.Document(), other->Id());
        REQUIRE(snapshot.has_value());
        REQUIRE(snapshot->sources.size() == 1);
        CHECK(snapshot->sources[0].name == "Other Share");
    }
    SUBCASE("a disk image is never written")
    {
        const auto snapshot = SourceGameListSnapshotBuilder::Build(project.Document(), image->Id());
        REQUIRE_FALSE(snapshot.has_value());
        CHECK(snapshot.error().ToString().find("disk image") != std::string::npos);
        CHECK(SourceGameListSnapshotBuilder::WhyNotWritable(project.Document(), image->Id()).find("disk image") != std::string::npos);
        CHECK(SourceGameListSnapshotBuilder::WhyNotWritable(project.Document(), share->Id()).empty());
    }
}
