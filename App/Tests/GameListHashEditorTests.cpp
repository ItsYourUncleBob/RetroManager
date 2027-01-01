// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "GameLists/GameListHashEditor.h"

using namespace RetroManager;

namespace
{

const std::string Crc = "0A1B2C3D";
const std::string Md5 = "00112233445566778899AABBCCDDEEFF";
const std::string Bom = "\xEF\xBB\xBF";

std::string Filled(const std::string& before, const std::vector<GameListHashFill>& fills)
{
    const auto result = GameListHashEditor::Fill(before, fills);
    REQUIRE_MESSAGE(result.has_value(), result.error().ToString());
    return *result;
}

GameListHashFill Both(std::size_t game)
{
    return GameListHashFill{game, Crc, Md5};
}

std::string WithCrlf(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        if (c == '\n')
            result += '\r';
        result += c;
    }
    return result;
}

} // namespace

TEST_CASE("Hash editor: absent elements go on their own lines after the last child, keeping BOM and line endings")
{
    const std::string before = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gameList>\n\t<game>\n\t\t<path>./Example Quest.zip</path>\n\t\t<name>Example Quest</name>\n\t</game>\n</gameList>\n";
    const std::string after = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gameList>\n\t<game>\n\t\t<path>./Example Quest.zip</path>\n\t\t<name>Example Quest</name>\n\t\t<crc32>" + Crc
                              + "</crc32>\n\t\t<md5>" + Md5 + "</md5>\n\t</game>\n</gameList>\n";
    CHECK(Filled(before, {Both(0)}) == after);
    CHECK(Filled(Bom + WithCrlf(before), {Both(0)}) == Bom + WithCrlf(after));
}

TEST_CASE("Hash editor: an entry on one line stays on one line")
{
    const std::string before = "<gameList><game><path>./a.sfc</path></game></gameList>";
    CHECK(Filled(before, {Both(0)}) == "<gameList><game><path>./a.sfc</path><crc32>" + Crc + "</crc32><md5>" + Md5 + "</md5></game></gameList>");
}

TEST_CASE("Hash editor: empty elements get the value; only what is missing is written")
{
    const std::string before = "<gameList>\n  <game>\n    <path>./a.sfc</path>\n    <md5 />\n  </game>\n  <game>\n    <path>./b.sfc</path>\n    <crc32>11111111</crc32>\n    <MD5></MD5>\n  </game>\n"
                               "  <game>\n    <path>./c.sfc</path>\n    <md5>  </md5>\n    <crc32/>\n  </game>\n</gameList>\n";
    const auto entries = GameListHashEditor::Read(before);
    REQUIRE(entries.has_value());
    REQUIRE(entries->size() == 3);
    CHECK((*entries)[0].needsCrc32);
    CHECK((*entries)[0].needsMd5);
    CHECK_FALSE((*entries)[1].needsCrc32);
    CHECK((*entries)[1].needsMd5);

    const std::string after = Filled(before, {Both(0), GameListHashFill{1, "", Md5}, Both(2)});
    CHECK(after == "<gameList>\n  <game>\n    <path>./a.sfc</path>\n    <md5>" + Md5 + "</md5>\n    <crc32>" + Crc + "</crc32>\n  </game>\n  <game>\n    <path>./b.sfc</path>\n    <crc32>11111111</crc32>\n    <MD5>" + Md5
                       + "</MD5>\n  </game>\n  <game>\n    <path>./c.sfc</path>\n    <md5>" + Md5 + "</md5>\n    <crc32>" + Crc + "</crc32>\n  </game>\n</gameList>\n");
}

TEST_CASE("Hash editor: a filled field is never changed, and bad values and entries are refused")
{
    const std::string before = "<gameList><game><path>./a.sfc</path><crc32>11111111</crc32></game></gameList>";
    CHECK_FALSE(GameListHashEditor::Fill(before, std::vector<GameListHashFill>{Both(0)}).has_value());
    CHECK_FALSE(GameListHashEditor::Fill(before, std::vector<GameListHashFill>{{0, "", "abc"}}).has_value());
    CHECK_FALSE(GameListHashEditor::Fill(before, std::vector<GameListHashFill>{{1, "", Md5}}).has_value());
    CHECK_FALSE(GameListHashEditor::Fill(before, std::vector<GameListHashFill>{{0, "", Md5}, {0, "", Md5}}).has_value());
}

TEST_CASE("Hash editor: comments, CDATA, entities, unknown elements, folders and duplicate paths")
{
    const std::string before = "<?xml version=\"1.0\"?>\n<!-- made-up <game> -->\n<gameList>\n  <folder>\n    <path>./Sub</path>\n  </folder>\n  <game id=\"1\" source=\"x>y\">\n    <path>./A &amp; B.sfc</path>\n"
                               "    <desc><![CDATA[<md5>not one</md5>]]></desc>\n    <extra a='1'><deep/></extra> <!-- kept -->\n  </game>\n  <game>\n    <path>./A &amp; B.sfc</path>\n  </game>\n</gameList>\n";
    const auto entries = GameListHashEditor::Read(before);
    REQUIRE(entries.has_value());
    REQUIRE(entries->size() == 2);
    CHECK((*entries)[0].romPath == "./A & B.sfc");
    const std::string after = Filled(before, {Both(0), Both(1)});
    const std::string values = "\n    <crc32>" + Crc + "</crc32>\n    <md5>" + Md5 + "</md5>";
    std::string expected = before;
    expected.insert(expected.find("<!-- kept -->") + std::string("<!-- kept -->").size(), values);
    expected.insert(expected.rfind("</path>") + std::string("</path>").size(), values);
    CHECK(after == expected);
}

TEST_CASE("Hash editor: nothing to fill gives identical bytes")
{
    const std::string complete = Bom + "<gameList>\r\n<game><path>./a</path><crc32>11111111</crc32><md5>x</md5></game>\r\n</gameList>\r\n";
    CHECK(Filled(complete, {}) == complete);
    const auto entries = GameListHashEditor::Read(complete);
    REQUIRE(entries.has_value());
    CHECK_FALSE((*entries)[0].needsCrc32);
    CHECK_FALSE((*entries)[0].needsMd5);
}

TEST_CASE("Hash editor: only clean UTF-8 lists are accepted")
{
    CHECK_FALSE(GameListHashEditor::Read("<gameList><game><name>\xE9</name></game></gameList>").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><gameList/>").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<gameList><game></gameList>").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<gameList/><gameList/>").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<gameList/> text").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<other/>").has_value());
    CHECK_FALSE(GameListHashEditor::Read("<!DOCTYPE gameList><gameList/>").has_value());
    CHECK(GameListHashEditor::Read("<?xml version=\"1.0\" encoding='utf-8'?><gameList/>").has_value());
}

TEST_CASE("Hash editor: the check refuses a change outside the filled fields")
{
    const std::string before = "<gameList><game><path>./a</path><name>One</name></game></gameList>";
    const std::vector<GameListHashFill> fills{{0, "", Md5}};
    const std::string good = Filled(before, fills);
    CHECK(GameListHashEditor::Check(before, good, fills).has_value());
    std::string renamed = good;
    renamed.replace(renamed.find("One"), 3, "Two");
    CHECK_FALSE(GameListHashEditor::Check(before, renamed, fills).has_value());
    CHECK_FALSE(GameListHashEditor::Check(before, before, fills).has_value());
}
