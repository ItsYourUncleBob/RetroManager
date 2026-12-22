// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <format>
#include <fstream>
#include <string>

#include "GameLists/GameListReader.h"
#include "GameLists/GameListValues.h"
#include "Support/TestBytes.h"
#include "Support/TestShareTree.h"
#include "Support/TestTreeSources.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

GameListResult Read(const std::string& xml)
{
    auto result = GameListReader::LoadText(xml, "Test.xml");
    REQUIRE_MESSAGE(result.has_value(), result.error().ToString());
    return std::move(*result);
}

const char* const FullEntry = R"(<?xml version="1.0"?>
<gameList>
  <provider><System>Super Nintendo</System></provider>
  <game id="4711" source="ExampleScraper">
    <path>./Example Quest.sfc</path>
    <name>Example Quest</name>
    <desc>A made-up game &amp; its &lt;story&gt;.</desc>
    <rating>0.8</rating>
    <releasedate>19930101T000000</releasedate>
    <developer>Made Up Works</developer>
    <publisher>Invented Games</publisher>
    <genre>Adventure</genre>
    <genreid>12</genreid>
    <players>1-2</players>
    <lang>en,fr</lang>
    <region>eu</region>
    <mode>single</mode>
    <family>quest</family>
    <arcadesystemname>none</arcadesystemname>
    <sortname>Quest, Example</sortname>
    <tags>one two</tags>
    <id>99</id>
    <crc32>0A1B2C3D</crc32>
    <md5>0123456789ABCDEF0123456789ABCDEF</md5>
    <cheevosHash>abcdef</cheevosHash>
    <cheevosId>321</cheevosId>
    <favorite>true</favorite>
    <hidden>1</hidden>
    <kidgame>false</kidgame>
    <playcount>7</playcount>
    <lastplayed>20240102T030405</lastplayed>
    <gametime>3600</gametime>
    <multidisk>2</multidisk>
    <image>./media/images/Example Quest.png</image>
    <thumbnail>./media/thumbnails/Example Quest.png</thumbnail>
    <marquee>./media/marquees/Example Quest.png</marquee>
    <fanart>./media/fanart/Example Quest.png</fanart>
    <boxback>./media/boxback/Example Quest.png</boxback>
    <bezel>./media/bezels/Example Quest.png</bezel>
    <map>./media/maps/Example Quest.png</map>
    <mix>./media/mixes/Example Quest.png</mix>
    <titleshot>./media/titleshots/Example Quest.png</titleshot>
    <wheel>./media/wheels/Example Quest.png</wheel>
    <magazine>./media/magazines/Example Quest.png</magazine>
    <cartridge>./media/cartridges/Example Quest.png</cartridge>
    <boxart>./media/boxart/Example Quest.png</boxart>
    <video>./media/videos/Example Quest.mp4</video>
    <manual>./media/manuals/Example Quest.pdf</manual>
    <controlpanel>./media/panels/Example Quest.png</controlpanel>
  </game>
</gameList>
)";

} // namespace

TEST_CASE("every field of a game is read")
{
    const GameListResult result = Read(FullEntry);
    CHECK(result.problems.empty());
    CHECK(result.list.platform == "Super Nintendo");
    REQUIRE(result.list.games.size() == 1);
    const GameListEntry& g = result.list.games[0];
    CHECK(g.romPath == "./Example Quest.sfc");
    CHECK(g.name == "Example Quest");
    CHECK(g.description == "A made-up game & its <story>.");
    CHECK(g.rating == doctest::Approx(0.8f));
    CHECK(g.releaseDate == "19930101T000000");
    CHECK(g.developer == "Made Up Works");
    CHECK(g.publisher == "Invented Games");
    CHECK(g.genre == "Adventure");
    CHECK(g.genreId == 12);
    CHECK(g.players == "1-2");
    CHECK(g.language == "en,fr");
    CHECK(g.region == "eu");
    CHECK(g.playMode == "single");
    CHECK(g.family == "quest");
    CHECK(g.arcadeSystemName == "none");
    CHECK(g.sortName == "Quest, Example");
    CHECK(g.tags == "one two");
    CHECK(g.screenScraperId == 99);
    CHECK(g.gameId == 4711);
    CHECK(g.source == "ExampleScraper");
    CHECK(g.crc32 == "0A1B2C3D");
    CHECK(g.md5 == "0123456789ABCDEF0123456789ABCDEF");
    CHECK(g.cheevosHash == "abcdef");
    CHECK(g.cheevosId == 321);
    CHECK(g.isFavorite);
    CHECK(g.isHidden);
    CHECK_FALSE(g.isKidGame);
    CHECK(g.playCount == 7);
    CHECK(g.lastPlayed == "20240102T030405");
    CHECK(g.gameTime == 3600);
    CHECK(g.multiDisk == "2");
    CHECK_FALSE(g.isFolder);
}

TEST_CASE("the fifteen media tags and custom tags are kept")
{
    const GameListResult result = Read(FullEntry);
    const GameListEntry& g = result.list.games[0];
    CHECK(g.image == "./media/images/Example Quest.png");
    CHECK(g.thumbnail == "./media/thumbnails/Example Quest.png");
    CHECK(g.marquee == "./media/marquees/Example Quest.png");
    CHECK(g.fanart == "./media/fanart/Example Quest.png");
    CHECK(g.boxback == "./media/boxback/Example Quest.png");
    CHECK(g.bezel == "./media/bezels/Example Quest.png");
    CHECK(g.map == "./media/maps/Example Quest.png");
    CHECK(g.mix == "./media/mixes/Example Quest.png");
    CHECK(g.titleshot == "./media/titleshots/Example Quest.png");
    CHECK(g.wheel == "./media/wheels/Example Quest.png");
    CHECK(g.magazine == "./media/magazines/Example Quest.png");
    CHECK(g.cartridge == "./media/cartridges/Example Quest.png");
    CHECK(g.boxart == "./media/boxart/Example Quest.png");
    CHECK(g.video == "./media/videos/Example Quest.mp4");
    CHECK(g.manual == "./media/manuals/Example Quest.pdf");
    // The map holds the standard tags again and the custom one, by lower-case tag; the scalar fields are not in it.
    CHECK(g.mediaPaths.size() == 16);
    CHECK(g.mediaPaths.at("video") == "./media/videos/Example Quest.mp4");
    CHECK(g.mediaPaths.at("controlpanel") == "./media/panels/Example Quest.png");
    CHECK_FALSE(g.mediaPaths.contains("name"));
    CHECK_FALSE(g.mediaPaths.contains("cheevoshash"));
    CHECK_FALSE(g.mediaPaths.contains("id"));
}

TEST_CASE("a tag in another case is still read and media tags are lower-cased")
{
    const GameListResult result = Read("<gameList><game><Path>./a.nes</Path><NAME>Alpha</NAME><Video>./v.mp4</Video><ControlPanel>./c.png</ControlPanel></game></gameList>");
    const GameListEntry& g = result.list.games[0];
    CHECK(g.romPath == "./a.nes");
    CHECK(g.name == "Alpha");
    CHECK(g.video == "./v.mp4");
    CHECK(g.mediaPaths.at("video") == "./v.mp4");
    CHECK(g.mediaPaths.at("controlpanel") == "./c.png");
}

TEST_CASE("missing and empty tags give the defaults and the name comes from the path")
{
    const GameListResult result = Read(R"(<gameList>
  <game><path>./Folder/Plain Game.v1.zip</path></game>
  <game><path>./Empty Tags.nes</path><name/><desc></desc><rating/><favorite/><playcount></playcount><image></image></game>
  <game><name>No Path</name></game>
  <game></game>
</gameList>)");
    REQUIRE(result.list.games.size() == 4);
    CHECK(result.list.games[0].name == "Plain Game.v1");
    const GameListEntry& e = result.list.games[1];
    CHECK(e.name == "Empty Tags");
    CHECK(e.description.empty());
    CHECK(e.rating == 0.0f);
    CHECK_FALSE(e.isFavorite);
    CHECK(e.playCount == 0);
    CHECK(e.mediaPaths.empty());
    CHECK(result.list.games[2].name == "No Path");
    CHECK(result.list.games[3].name == "Game_3");
    // Empty tags are not problems; the two entries without a path are.
    REQUIRE(result.problems.size() == 2);
    CHECK(result.problems[0].entryIndex == 2);
    CHECK(result.problems[1].entryIndex == 3);
    CHECK(result.problems[0].message.find("<path>") != std::string::npos);
}

TEST_CASE("folders, provider, attributes and the hash tag")
{
    const GameListResult result = Read(R"(<gameList>
  <folder><path>./Sub</path><name>Sub Folder</name><image>./sub.png</image></folder>
  <game id="0"><path>./a.sfc</path><hash>DEADBEEF</hash></game>
  <game id="12"><path>./b.sfc</path><hash>11111111</hash><crc32>22222222</crc32></game>
  <game><path>./c.sfc</path></game>
</gameList>)");
    CHECK(result.list.platform.empty());
    REQUIRE(result.list.folders.size() == 1);
    CHECK(result.list.folders[0].isFolder);
    CHECK(result.list.folders[0].name == "Sub Folder");
    CHECK(result.list.folders[0].image == "./sub.png");
    REQUIRE(result.list.games.size() == 3);
    CHECK(result.list.games[0].crc32 == "DEADBEEF");
    CHECK(result.list.games[0].gameId == 0);
    // <crc32> wins over <hash>.
    CHECK(result.list.games[1].crc32 == "22222222");
    CHECK(result.list.games[1].gameId == 12);
    CHECK(result.list.games[2].source.empty());
    CHECK(result.problems.empty());
}

TEST_CASE("boolean spellings and number formats")
{
    CHECK(GameListValues::ParseBool("true") == true);
    CHECK(GameListValues::ParseBool(" TRUE ") == true);
    CHECK(GameListValues::ParseBool("1") == true);
    CHECK(GameListValues::ParseBool("yes") == true);
    CHECK(GameListValues::ParseBool("false") == false);
    CHECK(GameListValues::ParseBool("0") == false);
    CHECK(GameListValues::ParseBool("") == false);
    CHECK_FALSE(GameListValues::ParseBool("maybe").has_value());
    CHECK(GameListValues::ParseInt("12") == 12);
    CHECK(GameListValues::ParseInt(" -3 ") == -3);
    CHECK(GameListValues::ParseInt("12.0") == 12);
    CHECK(GameListValues::ParseInt("") == 0);
    CHECK_FALSE(GameListValues::ParseInt("12x").has_value());
    CHECK_FALSE(GameListValues::ParseInt("99999999999").has_value());
    CHECK(GameListValues::ParseFloat("0.75") == doctest::Approx(0.75f));
    CHECK(GameListValues::ParseFloat("0,75") == doctest::Approx(0.75f));
    CHECK(GameListValues::ParseFloat("") == 0.0f);
    CHECK_FALSE(GameListValues::ParseFloat("high").has_value());
}

TEST_CASE("dates of every format found in old data normalise to one form")
{
    CHECK(GameListValues::NormalizeDate("19930101T000000") == "19930101T000000");
    CHECK(GameListValues::NormalizeDate("20240102T030405") == "20240102T030405");
    CHECK(GameListValues::NormalizeDate("19930101T0000") == "19930101T000000");
    CHECK(GameListValues::NormalizeDate("19930205") == "19930205T000000");
    CHECK(GameListValues::NormalizeDate("1993-02-05") == "19930205T000000");
    CHECK(GameListValues::NormalizeDate("1993-02-05T10:20:30") == "19930205T102030");
    CHECK(GameListValues::NormalizeDate("05/02/1993") == "19930205T000000");
    CHECK(GameListValues::NormalizeDate("02/1993") == "19930201T000000");
    CHECK(GameListValues::NormalizeDate("1993") == "19930101T000000");
    CHECK(GameListValues::NormalizeDate("199?").empty());
    CHECK(GameListValues::NormalizeDate("").empty());
    CHECK(GameListValues::NormalizeDate("unknown").empty());
    CHECK(GameListValues::NormalizeDate("31/13/1993").empty());
    CHECK(GameListValues::NormalizeDate("19930101T250000").empty());
}

TEST_CASE("a bad entry is reported and the rest is kept")
{
    const GameListResult result = Read(R"(<gameList>
  <game><path>./a.nes</path><name>Good One</name><playcount>3</playcount></game>
  <game><path>./b.nes</path><name>Bad Numbers</name><playcount>many</playcount><rating>high</rating><favorite>perhaps</favorite><genreid>5</genreid></game>
  <game id="abc"><path>./c.nes</path><name>Bad Id</name></game>
  <game><path>./d.nes</path><name>Good Two</name><gametime>10</gametime></game>
</gameList>)");
    REQUIRE(result.list.games.size() == 4);
    CHECK(result.list.games[0].playCount == 3);
    CHECK(result.list.games[1].name == "Bad Numbers");
    CHECK(result.list.games[1].playCount == 0);
    CHECK(result.list.games[1].genreId == 5);
    CHECK(result.list.games[3].gameTime == 10);
    REQUIRE(result.problems.size() == 4);
    CHECK(result.problems[0].entryIndex == 1);
    CHECK(result.problems[0].romPath == "./b.nes");
    CHECK(result.problems[0].message.find("playcount") != std::string::npos);
    CHECK(result.problems[1].message.find("rating") != std::string::npos);
    CHECK(result.problems[2].message.find("favorite") != std::string::npos);
    CHECK(result.problems[3].entryIndex == 2);
    CHECK(result.problems[3].message.find("id attribute") != std::string::npos);
}

TEST_CASE("a byte order mark, CDATA, entities and Unicode are read")
{
    const std::string xml = std::string("\xEF\xBB\xBF") + "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<gameList>\r\n"
        "<game><path>./Caf\xC3\xA9.sfc</path><name><![CDATA[Fish & <Chips>]]></name><desc>Line one.&#10;Line two &quot;quoted&quot; &apos;x&apos; \xE3\x82\xB2</desc></game>\r\n</gameList>\r\n";
    const GameListResult result = Read(xml);
    REQUIRE(result.list.games.size() == 1);
    CHECK(result.list.games[0].romPath == "./Caf\xC3\xA9.sfc");
    CHECK(result.list.games[0].name == "Fish & <Chips>");
    CHECK(result.list.games[0].description == "Line one.\nLine two \"quoted\" 'x' \xE3\x82\xB2");
}

TEST_CASE("names keep their spaces and odd characters")
{
    const GameListResult result = Read("<gameList><game><path>./a.nes</path><name>  Padded: Name / Two?  </name></game></gameList>");
    CHECK(result.list.games[0].name == "  Padded: Name / Two?  ");
}

TEST_CASE("a broken gamelist is an Error with the file and the line")
{
    const auto broken = GameListReader::LoadText("<gameList>\n  <game>\n    <path>./a.nes</path>\n  </gam>\n</gameList>\n", "Broken/gamelist.xml");
    REQUIRE_FALSE(broken.has_value());
    CHECK(broken.error().Line() == 4);
    CHECK(broken.error().File().generic_string().find("gamelist.xml") != std::string::npos);

    const auto wrongRoot = GameListReader::LoadText("<games><game/></games>", "Root.xml");
    REQUIRE_FALSE(wrongRoot.has_value());
    CHECK(wrongRoot.error().Message().find("gameList") != std::string_view::npos);
    CHECK_FALSE(GameListReader::LoadText("", "Empty.xml").has_value());
    CHECK_FALSE(GameListReader::LoadText("not xml at all", "Text.xml").has_value());
}

TEST_CASE("a gamelist is read from a folder and from an image, and from a local file")
{
    TestShareTree tree;
    tree.AddFile("/roms/snes/gamelist.xml", TestBytes::FromText(FullEntry));
    tree.AddFile("/roms/nes/gamelist.xml", TestBytes::FromText("<gameList><game><path>./a.nes</path></gameList>"));
    TestTreeSources sources("GameListSources", tree);

    for (const bool image : {false, true})
    {
        INFO(std::string(image ? "disk image" : "folder"));
        const std::shared_ptr<FileSource> source = image ? sources.OpenImage() : sources.OpenFolder();
        const auto result = GameListReader::Load(*source, "/roms/snes/gamelist.xml");
        REQUIRE_MESSAGE(result.has_value(), result.error().ToString());
        REQUIRE(result->list.games.size() == 1);
        CHECK(result->list.games[0].name == "Example Quest");
        CHECK(result->list.games[0].mediaPaths.size() == 16);

        // A broken list names the source and the file.
        const auto broken = GameListReader::Load(*source, "/roms/nes/gamelist.xml");
        REQUIRE_FALSE(broken.has_value());
        CHECK(broken.error().Line() > 0);
        CHECK(broken.error().ToString().find("gamelist.xml") != std::string::npos);

        // A missing list is an Error that says what was being read.
        const auto missing = GameListReader::Load(*source, "/roms/gba/gamelist.xml");
        REQUIRE_FALSE(missing.has_value());
        CHECK(missing.error().Message().find("gamelist") != std::string_view::npos);
    }

    const auto local = GameListReader::LoadFile(sources.FolderRoot() / "roms" / "snes" / "gamelist.xml");
    REQUIRE(local.has_value());
    CHECK(local->list.games.size() == 1);
    CHECK_FALSE(GameListReader::LoadFile(sources.FolderRoot() / "nothing.xml").has_value());
}

TEST_CASE("a synthetic gamelist of 20,000 games is read completely")
{
    std::string xml = "<?xml version=\"1.0\"?>\n<gameList>\n";
    constexpr int Count = 20000;
    for (int i = 0; i < Count; ++i)
    {
        xml += std::format("  <game id=\"{0}\"><path>./Game {0}.sfc</path><name>Made-up Game {0}</name><desc>Invented text for game {0}.</desc>"
                           "<rating>0.5</rating><releasedate>19930101T000000</releasedate><image>./media/images/Game {0}.png</image>"
                           "<video>./media/videos/Game {0}.mp4</video><favorite>{1}</favorite><playcount>{2}</playcount></game>\n",
                           i + 1, i % 2 == 0 ? "true" : "false", i % 7);
    }
    xml += "</gameList>\n";
    const GameListResult result = Read(xml);
    CHECK(result.problems.empty());
    REQUIRE(result.list.games.size() == static_cast<std::size_t>(Count));
    CHECK(result.list.games[19999].name == "Made-up Game 20000");
    CHECK(result.list.games[19999].gameId == 20000);
    CHECK(result.list.games[4].isFavorite);
    CHECK(result.list.games[5].playCount == 5);
}
