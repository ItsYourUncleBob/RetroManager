// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "XmlDocument.h"
#include "Identify/DatFileReader.h"
#include "Identify/DatHash.h"
#include "Support/TestFolder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Collects what a reader reports.
struct Collector : DatEntrySink
{
    std::string header;
    int headerCalls = 0;
    std::vector<DatEntry> entries;
    void OnHeader(const std::string& name) override
    {
        header = name;
        ++headerCalls;
    }
    void OnEntry(const DatEntry& entry) override { entries.push_back(entry); }
};

const char* const Sha1A = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
const char* const Md5A = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

const std::string LogiqxText = std::string(R"DAT(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE datafile PUBLIC "-//Logiqx//DTD ROM Management Datafile//EN" "http://www.logiqx.com/Dats/datafile.dtd" [
  <!ELEMENT datafile (header, game+)>
]>
<!-- a made-up DAT -->
<datafile>
  <header>
    <name>Example Console - Made Up</name>
    <description>Example Console - Made Up</description>
    <version>20240101</version>
  </header>
  <game name="Example Quest (USA) (Rev 1)">
    <category>Games</category>
    <description>Example Quest &amp; Friends (USA) (Rev 1)</description>
    <rom name="Example Quest (USA) (Rev 1).sfc" size="524288" crc="1A2B3C4D" md5="BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB" sha1="AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA" status="verified"/>
  </game>
  <machine name="demo1" cloneof="demo0">
    <description><![CDATA[Demo <One>]]></description>
    <rom name="a.bin" size="16" crc="ff"/>
    <rom name="b.bin" size="32" crc="00000002" sha1="not-a-hash"/>
    <disk name="d" sha1="cccccccccccccccccccccccccccccccccccccccc"/>
  </machine>
  <game name="Caf&#xE9; &#233; &lt;Game&gt;"><description>Unicode</description><rom name="u.rom" size="1"/></game>
</datafile>
)DAT");

const std::string ClrMameText = std::string(R"DAT(clrmamepro (
	name "Example Console - Made Up"
	description "Example Console - Made Up"
	version 20240101
)

game (
	name "Example Quest (USA) (Rev 1)"
	description "Example Quest (USA) (Rev 1)"
	region "USA"
	serial "EX-1"
	rom ( name "Example Quest (USA) (Rev 1).sfc" size 524288 crc 1A2B3C4D md5 BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB sha1 AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA )
)

game (
	name "Two \"Roms\" Game"
	description "Two Roms"
	rom ( name "side a.bin" size 16 crc ff )
	rom ( name "side b.bin" size 32 crc 00000002 sha1 not-a-hash )
	disk ( name d sha1 cccccccccccccccccccccccccccccccccccccccc )
	unknownkey "ignored"
)

machine (
	name demo1
	description "Demo One"
	rom ( name a.bin size 16 crc 00000003 )
)
)DAT");

const DatEntry* Find(const Collector& collector, const std::string& name)
{
    for (const DatEntry& entry : collector.entries)
    {
        if (entry.name == name)
            return &entry;
    }
    return nullptr;
}

void WriteBytes(const std::filesystem::path& file, const std::string& bytes)
{
    std::ofstream out(file, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

TEST_CASE("Hash text is normalised to the lower-case full-width form the games store")
{
    CHECK(DatHash::Crc32("1A2B3C4D") == "1a2b3c4d");
    CHECK(DatHash::Crc32("ff") == "000000ff");
    CHECK(DatHash::Crc32("0") == "00000000");
    CHECK(DatHash::Crc32("123456789").empty());
    CHECK(DatHash::Crc32("xyz").empty());
    CHECK(DatHash::Crc32("").empty());
    CHECK(DatHash::Md5("BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB") == Md5A);
    CHECK(DatHash::Md5("bbbb").empty());
    CHECK(DatHash::Sha1("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA") == Sha1A);
    CHECK(DatHash::Sha1(std::string(41, 'a')).empty());
    CHECK(DatHash::Size("524288") == 524288);
    CHECK(DatHash::Size("-1") == -1);
    CHECK(DatHash::Size("12x") == -1);
}

TEST_CASE("The Logiqx XML form is read: header, games, machines, entities, CDATA and the DOCTYPE")
{
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(LogiqxText, collector);
    CHECK(result.form == DatReadResult::Form::LogiqxXml);
    CHECK(result.IsDat());
    CHECK(result.malformed == 0);
    CHECK(collector.header == "Example Console - Made Up");
    CHECK(collector.headerCalls == 1);
    CHECK(result.headerName == collector.header);
    REQUIRE(collector.entries.size() == 3);
    CHECK(result.entries == 3);
    CHECK(result.roms == 4);

    const DatEntry& quest = collector.entries[0];
    CHECK(quest.name == "Example Quest (USA) (Rev 1)");
    CHECK(quest.description == "Example Quest & Friends (USA) (Rev 1)");
    REQUIRE(quest.roms.size() == 1);
    CHECK(quest.roms[0].name == "Example Quest (USA) (Rev 1).sfc");
    CHECK(quest.roms[0].size == 524288);
    CHECK(quest.roms[0].crc32 == "1a2b3c4d");
    CHECK(quest.roms[0].md5 == Md5A);
    CHECK(quest.roms[0].sha1 == Sha1A);

    const DatEntry& demo = collector.entries[1];
    CHECK(demo.name == "demo1");
    CHECK(demo.description == "Demo <One>");
    REQUIRE(demo.roms.size() == 2); // the <disk> is not a ROM
    CHECK(demo.roms[0].crc32 == "000000ff");
    CHECK(demo.roms[0].sha1.empty());
    CHECK(demo.roms[1].sha1.empty()); // not a hash: dropped, the ROM stays
    CHECK(demo.roms[1].crc32 == "00000002");

    CHECK(collector.entries[2].name == "Caf\xC3\xA9 \xC3\xA9 <Game>");
    CHECK(collector.entries[2].roms[0].size == 1);
    CHECK(collector.entries[2].roms[0].crc32.empty());
}

TEST_CASE("The clrmamepro text form is read: header, quoted names with escapes, several ROMs, unknown keys")
{
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(ClrMameText, collector);
    CHECK(result.form == DatReadResult::Form::ClrMamePro);
    CHECK(result.malformed == 0);
    CHECK(collector.header == "Example Console - Made Up");
    REQUIRE(collector.entries.size() == 3);
    const DatEntry& quest = collector.entries[0];
    CHECK(quest.name == "Example Quest (USA) (Rev 1)");
    REQUIRE(quest.roms.size() == 1);
    CHECK(quest.roms[0].crc32 == "1a2b3c4d");
    CHECK(quest.roms[0].md5 == Md5A);
    CHECK(quest.roms[0].sha1 == Sha1A);
    CHECK(quest.roms[0].size == 524288);
    const DatEntry& two = collector.entries[1];
    CHECK(two.name == "Two \"Roms\" Game");
    REQUIRE(two.roms.size() == 2);
    CHECK(two.roms[0].name == "side a.bin");
    CHECK(two.roms[0].crc32 == "000000ff");
    CHECK(two.roms[1].sha1.empty());
    CHECK(collector.entries[2].name == "demo1");
    CHECK(collector.entries[2].description == "Demo One");
}

TEST_CASE("Both forms give the same entries for the same content")
{
    // The XML above has the same three games as the text; compare what both give for the first.
    Collector xml;
    Collector text;
    (void)DatFileReader::ReadText(LogiqxText, xml);
    (void)DatFileReader::ReadText(ClrMameText, text);
    REQUIRE(xml.entries.size() >= 1);
    REQUIRE(text.entries.size() >= 1);
    CHECK(xml.entries[0].roms[0].sha1 == text.entries[0].roms[0].sha1);
    CHECK(xml.entries[0].roms[0].crc32 == text.entries[0].roms[0].crc32);
    CHECK(xml.entries[0].roms[0].size == text.entries[0].roms[0].size);
}

TEST_CASE("The streaming XML reader agrees with the library's XML reader")
{
    Collector collector;
    (void)DatFileReader::ReadText(LogiqxText, collector);
    std::expected<XmlDocument, Error> document = XmlDocument::LoadString(LogiqxText);
    REQUIRE(document.has_value());
    const XmlNode root = document->DocumentElement();
    std::size_t index = 0;
    for (const XmlNode& child : root.Children())
    {
        const std::string tag = child.Name();
        if (tag != "game" && tag != "machine")
            continue;
        REQUIRE(index < collector.entries.size());
        const DatEntry& entry = collector.entries[index++];
        CHECK(child.AttributeOr("name", "") == entry.name);
        std::size_t roms = 0;
        for (const XmlNode& rom : child.Children("rom"))
        {
            REQUIRE(roms < entry.roms.size());
            CHECK(rom.AttributeOr("name", "") == entry.roms[roms].name);
            ++roms;
        }
        CHECK(roms == entry.roms.size());
    }
    CHECK(index == collector.entries.size());
}

TEST_CASE("The form is found from the content, not the extension, and a byte order mark or white space first is fine")
{
    TestFolder folder("DatFormDetect");
    WriteBytes(folder.Path() / "a.txt", "\xEF\xBB\xBF\n  " + LogiqxText);
    WriteBytes(folder.Path() / "b.xml", ClrMameText);
    WriteBytes(folder.Path() / "c.dat", LogiqxText);
    for (const char* name : {"a.txt", "b.xml", "c.dat"})
    {
        Collector collector;
        const DatReadResult result = DatFileReader::Read(folder.Path() / name, collector);
        CHECK_MESSAGE(result.IsDat(), name);
        CHECK_MESSAGE(collector.entries.size() == 3, name);
        CHECK_MESSAGE(collector.header == "Example Console - Made Up", name);
    }
    Collector collector;
    CHECK(DatFileReader::Read(folder.Path() / "b.xml", collector).form == DatReadResult::Form::ClrMamePro);
    CHECK(DatFileReader::Read(folder.Path() / "c.dat", collector).form == DatReadResult::Form::LogiqxXml);
}

TEST_CASE("Files that are not DAT files are said so and never crash the reader")
{
    TestFolder folder("DatNotDat");
    {
        Collector collector;
        const DatReadResult result = DatFileReader::Read(folder.Path() / "missing.dat", collector);
        CHECK(result.unreadable);
        CHECK_FALSE(result.IsDat());
    }
    const std::vector<std::pair<std::string, std::string>> cases = {{"empty", ""},
                                                                     {"spaces", "  \n\t "},
                                                                     {"gamelist", "<?xml version=\"1.0\"?><gameList><game><path>./a.sfc</path><name>A</name></game></gameList>"},
                                                                     {"text", "Hello, this is a readme.\nNothing to see here."},
                                                                     {"binary", std::string("\x01\x02\x03(\x04\xFF)\"", 8)}};
    for (const auto& [name, text] : cases)
    {
        WriteBytes(folder.Path() / (name + ".dat"), text);
        Collector collector;
        const DatReadResult result = DatFileReader::Read(folder.Path() / (name + ".dat"), collector);
        CHECK_MESSAGE(!result.IsDat(), name);
        CHECK_MESSAGE(collector.entries.empty(), name);
    }
}

TEST_CASE("A damaged entry is skipped and counted, the rest of the file is kept (text form)")
{
    const std::string text = R"DAT(clrmamepro ( name "Damaged Made Up" )
game ( description "no name here" rom ( name x size 1 crc 1 ) )
game ( name "Good One" rom ( name g.bin size 4 crc 00000001 ) )
) stray
game ( name "Cut off" rom ( name c.bin size 4 crc 00000002
)DAT";
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(text, collector);
    REQUIRE(collector.entries.size() == 1);
    CHECK(collector.entries[0].name == "Good One");
    CHECK(result.malformed == 3); // no name, the stray ')', the entry that ends with the file
    CHECK(collector.header == "Damaged Made Up");
    CHECK_FALSE(result.problems.empty());
}

TEST_CASE("A damaged entry is skipped and counted, the rest of the file is kept (XML form)")
{
    const std::string text = R"DAT(<datafile><header><name>Damaged XML</name></header>
<game><description>no name</description><rom name="x" size="1"/></game>
<game name="Good One"><rom name="g.bin" size="4" crc="00000001"/></game>
<game name="Cut off"><rom name="c.bin" size="4" crc="00000002")DAT";
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(text, collector);
    REQUIRE(collector.entries.size() == 1);
    CHECK(collector.entries[0].name == "Good One");
    CHECK(result.malformed >= 2);
    CHECK(collector.header == "Damaged XML");
}

TEST_CASE("Comments, processing instructions and unclosed elements do not confuse the XML reader")
{
    const std::string text = R"DAT(<datafile><!-- --- tricky - -- comment ---><header><name>Tricky</name></header>
<?pi something ?>
<game name="One"><description>One</description><rom name="o" size="1" crc="01"/></game>
<game name="Two"><description>Two<rom name="t" size="2" crc="02"/></game>
<game name="Three"/>
</datafile>)DAT";
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(text, collector);
    CHECK(collector.header == "Tricky");
    REQUIRE(collector.entries.size() == 3);
    CHECK(collector.entries[0].roms.size() == 1);
    CHECK(collector.entries[1].name == "Two");
    CHECK(collector.entries[2].roms.empty());
    CHECK(result.malformed >= 1); // the unclosed <description>
}

TEST_CASE("Reading stops when the cancel flag is set")
{
    std::string text = "<datafile><header><name>Big</name></header>";
    for (int i = 0; i < 30000; ++i)
        text += "<game name=\"G" + std::to_string(i) + "\"><rom name=\"r\" size=\"1\"/></game>";
    text += "</datafile>";
    std::atomic<bool> cancel{true};
    Collector collector;
    const DatReadResult result = DatFileReader::ReadText(text, collector, &cancel);
    CHECK(result.cancelled);
    CHECK(collector.entries.size() < 30000);
}

TEST_CASE("A file larger than the read block is read whole, both forms")
{
    TestFolder folder("DatLarge");
    std::string xml = "<datafile><header><name>Large XML</name></header>\n";
    std::string text = "clrmamepro ( name \"Large Text\" )\n";
    for (int i = 0; i < 20000; ++i)
    {
        const std::string name = "Made-up Game " + std::to_string(i);
        xml += "<game name=\"" + name + "\"><description>" + name + "</description><rom name=\"" + name + ".bin\" size=\"" + std::to_string(i) + "\" crc=\"" + DatHash::Crc32("a") + "\"/></game>\n";
        text += "game ( name \"" + name + "\" description \"" + name + "\" rom ( name \"" + name + ".bin\" size " + std::to_string(i) + " crc a ) )\n";
    }
    xml += "</datafile>\n";
    WriteBytes(folder.Path() / "large.xml", xml);
    WriteBytes(folder.Path() / "large.dat", text);
    REQUIRE(xml.size() > 512 * 1024);
    for (const char* name : {"large.xml", "large.dat"})
    {
        Collector collector;
        const DatReadResult result = DatFileReader::Read(folder.Path() / name, collector);
        CHECK_MESSAGE(result.malformed == 0, name);
        REQUIRE_MESSAGE(collector.entries.size() == 20000, name);
        CHECK_MESSAGE(collector.entries.back().name == "Made-up Game 19999", name);
        CHECK_MESSAGE(collector.entries.back().roms[0].size == 19999, name);
    }
}
