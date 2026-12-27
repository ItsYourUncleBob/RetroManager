// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "GameLists/GameListMerger.h"

using namespace RetroManager;

namespace
{

constexpr const char* Existing =
    "<?xml version=\"1.0\"?>\n"
    "<!-- made by a device -->\n"
    "<gameList>\n"
    "  <provider><System>Example</System></provider>\n"
    "  <game id=\"7\">\n"
    "    <path>./Example Quest.sfc</path>\n"
    "    <name>Old Name</name>\n"
    "    <desc>Old description.</desc>\n"
    "    <playcount>5</playcount>\n"
    "    <lastplayed>20240102T030405</lastplayed>\n"
    "    <gametime>600</gametime>\n"
    "    <favorite>true</favorite>\n"
    "    <devicenote>keep me</devicenote>\n"
    "  </game>\n"
    "  <!-- between entries -->\n"
    "  <game>\n"
    "    <path>./Device Only.sfc</path>\n"
    "    <name>Device Only</name>\n"
    "  </game>\n"
    "  <folder>\n"
    "    <path>./Folder</path>\n"
    "    <name>A Folder</name>\n"
    "  </folder>\n"
    "  <game>\n"
    "    <path>./Gone Game.sfc</path>\n"
    "    <name>Gone Game</name>\n"
    "    <image>./media/images/Gone Game.png</image>\n"
    "  </game>\n"
    "</gameList>\n";

struct Item
{
    ImportGameValues values;
    GameListMergeGame game;
};

Item MakeItem(const std::string& path, const std::string& name)
{
    Item item;
    item.values.name = name;
    item.values.romPath = path;
    item.game.path = path;
    return item;
}

GameListMergeInput InputFor(Item& item, bool keepDeviceState = true)
{
    item.game.values = &item.values;
    GameListMergeInput input;
    input.games.push_back(item.game);
    input.keepDeviceState = keepDeviceState;
    return input;
}

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

std::string Merged(const GameListMergeInput& input)
{
    const auto result = GameListMerger::Merge(input);
    REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
    return result->text;
}

} // namespace

TEST_CASE("a new game list gets the project's games, empty values left out, in the old writer's formats")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    item.values.description = "A made-up game.";
    item.values.rating = 0.8f;
    item.values.releaseDate = "19930401T000000";
    item.values.developer = "Made Up Works";
    item.values.sortName = "Quest, Example";
    item.values.gameId = 12;
    item.values.screenScraperId = 321;
    item.game.media.emplace_back("image", "./media/images/Example Quest.png");
    item.game.makeFavorite = true;
    const GameListMergeInput input = InputFor(item);
    const auto result = GameListMerger::Merge(input);
    REQUIRE(result.has_value());
    CHECK(result->added == 1);
    const std::string expected =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<gameList>\n"
        "  <game id=\"12\">\n"
        "    <path>./Example Quest.sfc</path>\n"
        "    <name>Example Quest</name>\n"
        "    <desc>A made-up game.</desc>\n"
        "    <rating>0.8</rating>\n"
        "    <releasedate>19930401T000000</releasedate>\n"
        "    <developer>Made Up Works</developer>\n"
        "    <sortname>Quest, Example</sortname>\n"
        "    <id>321</id>\n"
        "    <favorite>true</favorite>\n"
        "    <image>./media/images/Example Quest.png</image>\n"
        "  </game>\n"
        "</gameList>\n";
    CHECK(result->text == expected);
}

TEST_CASE("merging keeps unknown elements, comments, folder entries and the order of the entries")
{
    Item item = MakeItem("./Example Quest.sfc", "New Name");
    item.values.description = "New description.";
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = Existing;
    const std::string text = Merged(input);
    CHECK(Contains(text, "<!-- made by a device -->"));
    CHECK(Contains(text, "<!-- between entries -->"));
    CHECK(Contains(text, "<provider>"));
    CHECK(Contains(text, "<devicenote>keep me</devicenote>"));
    CHECK(Contains(text, "<folder>"));
    CHECK(Contains(text, "<name>Device Only</name>"));
    CHECK(Contains(text, "<name>New Name</name>"));
    CHECK(Contains(text, "<desc>New description.</desc>"));
    CHECK(!Contains(text, "Old Name"));
    // The order: provider, then the entries as they were.
    CHECK(text.find("Example Quest.sfc") < text.find("Device Only.sfc"));
    CHECK(text.find("Device Only.sfc") < text.find("<folder>"));
    CHECK(text.find("<folder>") < text.find("Gone Game.sfc"));
    CHECK(Contains(text, "<game id=\"7\">"));
}

TEST_CASE("the device's play state and flags stay; the device wins on favourite and kid game")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    item.values.playCount = 99;
    item.values.lastPlayed = "20200101T000000";
    item.values.gameTime = 1;
    item.game.makeFavorite = false;
    item.game.makeKidGame = true;
    GameListMergeInput input = InputFor(item, true);
    input.hasExisting = true;
    input.existingText = Existing;
    const std::string text = Merged(input);
    CHECK(Contains(text, "<playcount>5</playcount>"));
    CHECK(Contains(text, "<lastplayed>20240102T030405</lastplayed>"));
    CHECK(Contains(text, "<gametime>600</gametime>"));
    CHECK(Contains(text, "<favorite>true</favorite>"));
    CHECK(!Contains(text, "<kidgame>"));
}

TEST_CASE("make favourite and make kid game apply to a game new to the destination")
{
    Item item = MakeItem("./New Game.sfc", "New Game");
    item.game.makeFavorite = true;
    item.game.makeKidGame = true;
    item.values.playCount = 3;
    GameListMergeInput input = InputFor(item, true);
    input.hasExisting = true;
    input.existingText = Existing;
    const std::string text = Merged(input);
    const std::size_t entry = text.find("New Game.sfc");
    REQUIRE(entry != std::string::npos);
    const std::string fromEntry = text.substr(entry);
    CHECK(Contains(fromEntry, "<favorite>true</favorite>"));
    CHECK(Contains(fromEntry, "<kidgame>true</kidgame>"));
    CHECK(Contains(fromEntry, "<playcount>3</playcount>"));
    // The new entry is last.
    CHECK(text.find("Gone Game.sfc") < entry);
}

TEST_CASE("with KeepDeviceState off the project's values are written")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    item.values.playCount = 3;
    item.game.makeFavorite = false;
    item.game.makeKidGame = true;
    GameListMergeInput input = InputFor(item, false);
    input.hasExisting = true;
    input.existingText = Existing;
    const std::string text = Merged(input);
    CHECK(Contains(text, "<playcount>3</playcount>"));
    CHECK(!Contains(text, "<lastplayed>20240102T030405</lastplayed>"));
    CHECK(!Contains(text, "<gametime>600</gametime>"));
    CHECK(!Contains(text, "<favorite>true</favorite>"));
    CHECK(Contains(text, "<kidgame>true</kidgame>"));
}

TEST_CASE("a project value that is empty never blanks what the destination has")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = Existing;
    CHECK(Contains(Merged(input), "<desc>Old description.</desc>"));
}

TEST_CASE("entries of files that an earlier export wrote and that are gone are removed; others stay")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = Existing;
    input.retiredRomFiles = {"Gone Game.sfc"};
    input.retiredFiles = {"Gone Game.sfc", "media/images/Gone Game.png"};
    const auto result = GameListMerger::Merge(input);
    REQUIRE(result.has_value());
    CHECK(result->removed == 1);
    CHECK(!Contains(result->text, "Gone Game"));
    CHECK(Contains(result->text, "Device Only"));
    // A game the project still has is never removed, whatever the manifest says.
    input.retiredRomFiles.insert("Example Quest.sfc");
    CHECK(Contains(Merged(input), "Example Quest.sfc"));
    // A folder game is removed when a file below it is retired.
    input.existingText = "<gameList><game><path>./Disc Game.ps3</path><name>Disc Game</name></game></gameList>";
    input.retiredRomFiles = {"Disc Game.ps3/PS3_GAME/EBOOT.BIN"};
    CHECK(!Contains(Merged(input), "Disc Game"));
}

TEST_CASE("a media tag that points at a retired file is removed from the entry")
{
    Item item = MakeItem("./Gone Game.sfc", "Gone Game");
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = Existing;
    input.retiredFiles = {"media/images/Gone Game.png"};
    const std::string text = Merged(input);
    CHECK(!Contains(text, "Gone Game.png"));
    CHECK(Contains(text, "<name>Gone Game</name>"));
}

TEST_CASE("a game list that is not well-formed, or has another root, is an error and is never merged")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = "<gameList><game><path>./a.sfc</path></gameList>";
    CHECK(!GameListMerger::Merge(input).has_value());
    input.existingText = "<other><game/></other>";
    CHECK(!GameListMerger::Merge(input).has_value());
    input.existingText = "  \n";
    CHECK(GameListMerger::Merge(input).has_value());
}

TEST_CASE("merging the same input into its own output changes nothing (the output is stable)")
{
    Item item = MakeItem("./Example Quest.sfc", "Example Quest");
    item.values.description = "A made-up game.";
    item.values.rating = 0.65f;
    item.values.sortName = "Quest";
    item.game.media.emplace_back("image", "./media/images/Example Quest.png");
    GameListMergeInput input = InputFor(item);
    input.hasExisting = true;
    input.existingText = Existing;
    const std::string first = Merged(input);
    input.existingText = first;
    const auto second = GameListMerger::Merge(input);
    REQUIRE(second.has_value());
    CHECK(second->text == first);
    CHECK(second->added == 0);
    CHECK(second->updated == 0);
    CHECK(second->removed == 0);
}
