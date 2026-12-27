// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "Bios/BiosList.h"
#include "Bios/BiosListReader.h"

using namespace RetroManager;

namespace
{

// A made-up list in the shape of a Batocera share's bios/readme.txt.
const std::string Example =
    "Example Console:\n"
    "0123456789abcdef0123456789abcdef bios/example_bios.bin\n"
    "89ABCDEF0123456789abcdef01234567 bios/example_bios.bin\n"
    " bios/folder/optional_file.rom\n"
    "fedcba9876543210fedcba9876543210 bios/folder/optional_file.rom\n"
    "\n"
    "Another System:\n"
    "00112233445566778899aabbccddeeff bios/another.zip\n";

} // namespace

TEST_CASE("a BIOS list is read into systems with their files and accepted MD5 values")
{
    const BiosList list = BiosListReader::Parse(Example);
    REQUIRE(list.systems.size() == 2);
    CHECK(list.notes.empty());
    CHECK(list.systems[0].heading == "Example Console");
    REQUIRE(list.systems[0].files.size() == 2);
    CHECK(list.systems[0].files[0].path == "bios/example_bios.bin");
    CHECK(list.systems[0].files[0].md5 == std::vector<std::string>{"0123456789abcdef0123456789abcdef", "89abcdef0123456789abcdef01234567"});
    // A line with a leading space and no hash is a file with no known hash; the same path with a hash joins it.
    CHECK(list.systems[0].files[1].path == "bios/folder/optional_file.rom");
    CHECK(list.systems[0].files[1].md5 == std::vector<std::string>{"fedcba9876543210fedcba9876543210"});
    CHECK(list.systems[1].heading == "Another System");
    CHECK(list.systems[1].files[0].path == "bios/another.zip");
    CHECK(list.FilesWithHashes() == 3);
}

TEST_CASE("a BIOS list tolerates CR LF, a byte order mark and spaces at the end of lines")
{
    std::string text = "\xEF\xBB\xBF";
    for (const char c : Example)
    {
        if (c == '\n')
            text += "  \r\n";
        else
            text += c;
    }
    const BiosList list = BiosListReader::Parse(text);
    REQUIRE(list.systems.size() == 2);
    CHECK(list.systems[0].heading == "Example Console");
    CHECK(list.systems[0].files[0].path == "bios/example_bios.bin");
    CHECK(list.systems[1].files[0].path == "bios/another.zip");
    CHECK(list.notes.empty());
}

TEST_CASE("lines of a BIOS list that are not understood are kept as notes")
{
    const BiosList list = BiosListReader::Parse(
        "stray line before any heading\n"
        "Example Console:\n"
        "this is neither a hash line nor indented\n"
        "0123456789abcdef0123456789abcdef \n"
        " bios/a.bin\n"
        "\n"
        "bios/after_blank_line.bin\n"
        "Example Console:\n"
        " bios/b.bin\n");
    REQUIRE(list.systems.size() == 1);
    // The heading that comes again continues the same system.
    REQUIRE(list.systems[0].files.size() == 2);
    CHECK(list.systems[0].files[0].path == "bios/a.bin");
    CHECK(list.systems[0].files[1].path == "bios/b.bin");
    CHECK(list.notes.size() == 4);
    CHECK(list.notes[0].find("stray line") != std::string::npos);
}

TEST_CASE("an empty or heading-less text gives an empty list")
{
    CHECK(BiosListReader::Parse("").IsEmpty());
    CHECK(BiosListReader::Parse("\n\n   \n").IsEmpty());
    CHECK(BiosListReader::Parse("0123456789abcdef0123456789abcdef bios/x.bin\n").IsEmpty());
}

TEST_CASE("lists merge: the first list that has a heading keeps it, headings match without regard to case")
{
    BiosList first = BiosListReader::Parse("Example Console:\n bios/first.bin\n");
    const BiosList second = BiosListReader::Parse("  example console :\n bios/second.bin\n\nOther:\n bios/other.bin\n");
    first.MergeFrom(second);
    REQUIRE(first.systems.size() == 2);
    CHECK(first.Find("EXAMPLE CONSOLE")->files[0].path == "bios/first.bin");
    CHECK(first.Find("other")->files[0].path == "bios/other.bin");
    CHECK(first.Find("missing") == nullptr);
}
