// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Curation/ListFileReader.h"
#include "Curation/TopListLocator.h"
#include "Support/TestFolder.h"
#include "Support/TestImportProject.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::vector<std::string> Texts(const ListFile& file)
{
    std::vector<std::string> texts;
    for (const ListFileEntry& entry : file.entries)
        texts.push_back(entry.text);
    return texts;
}

} // namespace

TEST_CASE("A list file has one game per line, in rank order")
{
    const ListFile file = ListFileReader::Parse("Mystic Quest\nDark Journey (USA)\n  Spaced Title  \n");
    CHECK(Texts(file) == std::vector<std::string>{"Mystic Quest", "Dark Journey (USA)", "Spaced Title"});
    CHECK(file.entries[0].line == 1);
    CHECK(file.entries[2].line == 3);
    CHECK(file.encoding == "UTF-8");
}

TEST_CASE("Comments, blank lines and the line endings")
{
    const ListFile file = ListFileReader::Parse("# The top games\r\n\r\nMystic Quest\r\n   # indented comment\r\n\r\nDark Journey\rThird\n\n");
    CHECK(Texts(file) == std::vector<std::string>{"Mystic Quest", "Dark Journey", "Third"});
    CHECK(file.commentLines == 2);
    CHECK(file.blankLines == 3);
    // Line numbers count the comments and the blank lines.
    CHECK(file.entries[0].line == 3);
    CHECK(file.entries[1].line == 6);
    CHECK(file.entries[2].line == 7);
    // No final line ending.
    CHECK(ListFileReader::Parse("One\nTwo").entries.size() == 2);
    CHECK(ListFileReader::Parse("").entries.empty());
    CHECK(ListFileReader::Parse("\n\n").entries.empty());
}

TEST_CASE("A colon separates the titles a game is known by")
{
    const ListFile file = ListFileReader::Parse("Mystic Quest: Dark Journey :  Third Name\nOnly One\n:\nTrailing:\n: Leading\n");
    REQUIRE(file.entries.size() == 4);
    CHECK(file.entries[0].aliases == std::vector<std::string>{"Mystic Quest", "Dark Journey", "Third Name"});
    CHECK(file.entries[0].text == "Mystic Quest: Dark Journey :  Third Name");
    CHECK(file.entries[1].aliases == std::vector<std::string>{"Only One"});
    CHECK(file.entries[2].aliases == std::vector<std::string>{"Trailing"});
    CHECK(file.entries[3].aliases == std::vector<std::string>{"Leading"});
    CHECK(file.emptyEntries == 1);
}

TEST_CASE("A game named twice is kept once, at its first place")
{
    const ListFile file = ListFileReader::Parse("Mystic Quest\nDark Journey\nMYSTIC QUEST\nDark Journey: Other\nMystic Quest\n");
    CHECK(Texts(file) == std::vector<std::string>{"Mystic Quest", "Dark Journey", "Dark Journey: Other"});
    CHECK(file.duplicateLines == 2);
}

TEST_CASE("Encodings: UTF-8 with and without a byte order mark, UTF-16, and Windows-1252")
{
    const ListFile bom = ListFileReader::Parse("\xEF\xBB\xBFMystic Quest\nPok\xC3\xA9mon Quest\n");
    CHECK(bom.encoding == "UTF-8 (with BOM)");
    CHECK(Texts(bom) == std::vector<std::string>{"Mystic Quest", "Pok\xC3\xA9mon Quest"});
    // UTF-16 little endian and big endian, with a byte order mark.
    const std::string little("\xFF\xFE" "M\0y\0\n\0\xE9\0", 10);
    const ListFile utf16 = ListFileReader::Parse(little);
    CHECK(utf16.encoding == "UTF-16");
    CHECK(Texts(utf16) == std::vector<std::string>{"My", "\xC3\xA9"});
    const std::string big("\xFE\xFF" "\0M\0y\0\n\0\xE9", 10);
    CHECK(Texts(ListFileReader::Parse(big)) == std::vector<std::string>{"My", "\xC3\xA9"});
    // Bytes that are not UTF-8: Windows-1252 (e acute is 0xE9, the right single quote 0x92).
    const ListFile legacy = ListFileReader::Parse("Pok\xE9mon\nHero\x92s Quest\n");
    CHECK(legacy.encoding == "Windows-1252");
    CHECK(Texts(legacy) == std::vector<std::string>{"Pok\xC3\xA9mon", "Hero\xE2\x80\x99s Quest"});
}

TEST_CASE("A list file is read from disk")
{
    TestFolder folder("ListFileReader");
    TestImportProject::WriteText(folder.Path() / "Snes.txt", "# top games\nMystic Quest\n");
    const auto file = ListFileReader::Read(folder.Path() / "Snes.txt");
    REQUIRE(file.has_value());
    CHECK(file->entries.size() == 1);
    const auto missing = ListFileReader::Read(folder.Path() / "Missing.txt");
    CHECK_FALSE(missing.has_value());
}

TEST_CASE("The list of a system is found by its id or its display name")
{
    TestFolder folder("TopListLocator");
    for (const char* name : {"Amiga1200.txt", "3do.txt", "Snes.txt", "notes.md", "Super Nintendo.txt"})
        TestImportProject::WriteText(folder.Path() / name, "x\n");
    CHECK(TopListLocator::Find(folder.Path(), "amiga1200", "Commodore Amiga 1200").filename() == "Amiga1200.txt");
    CHECK(TopListLocator::Find(folder.Path(), "3do", "3DO").filename() == "3do.txt");
    CHECK(TopListLocator::Find(folder.Path(), "snes", "Super Nintendo").filename() == "Snes.txt");
    CHECK(TopListLocator::Find(folder.Path(), "nes", "Super Nintendo").filename() == "Super Nintendo.txt");
    CHECK(TopListLocator::Find(folder.Path(), "nes", "Nintendo").empty());
    CHECK(TopListLocator::Find(folder.Path() / "missing", "nes", "Nintendo").empty());
    CHECK(TopListLocator::Find({}, "nes", "Nintendo").empty());
}
