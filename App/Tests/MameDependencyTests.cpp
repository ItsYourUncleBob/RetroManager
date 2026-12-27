// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Bios/MameDependencies.h"
#include "Bios/MameDependencyReader.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A made-up -listxml: a BIOS with a CHD, a parent that needs it, a clone, devices (one with ROMs, one without, one that uses another
// device) and a machine with a nodump ROM only.
const std::string ListXml = R"xml(<?xml version="1.0"?>
<!DOCTYPE mame [
<!ELEMENT mame (machine+)>
]>
<mame build="0.999 (made up)" debug="no" mameconfig="10">
	<machine name="examplebios" isbios="yes">
		<description>Example BIOS</description>
		<rom name="bios.rom" size="16" crc="00000001" sha1="0000000000000000000000000000000000000001"/>
		<disk name="bios" sha1="0000000000000000000000000000000000000002"/>
	</machine>
	<machine name="parentgame" romof="examplebios">
		<description>Parent &amp; Game</description>
		<year>1999</year>
		<rom name="p.rom" bios="b1" size="16" crc="00000003"/>
		<device_ref name="chipa"/>
		<device_ref name="chipb"/>
		<device_ref name="plainchip"/>
		<chip type="cpu" tag="maincpu" name="Z80" clock="4000000"/>
	</machine>
	<machine name="clonegame" cloneof="parentgame" romof="parentgame">
		<rom name="c.rom" merge="p.rom" size="16" crc="00000003"/>
		<rom name="d.rom" status="nodump" size="16"/>
		<device_ref name="CHIPA"/>
	</machine>
	<machine name="chipa" isdevice="yes" runnable="no">
		<rom name="a.rom" size="16" crc="00000004"/>
		<device_ref name="chipc"/>
	</machine>
	<machine name="chipb" isdevice="yes" romof="chipbparent">
		<rom name="b.rom" size="16" crc="00000005"/>
	</machine>
	<machine name="chipbparent" isdevice="yes">
		<rom name="bp.rom" size="16" crc="00000006"/>
	</machine>
	<machine name="chipc" isdevice="yes">
		<rom name="c.rom" size="16" crc="00000007"/>
		<device_ref name="chipa"/>
	</machine>
	<machine name="plainchip" isdevice="yes"/>
	<machine name="nodumponly">
		<rom name="x.rom" status="nodump" size="16"/>
		<disk name="x" status="nodump"/>
	</machine>
</mame>
)xml";

MameDependencies Read(const std::string& text)
{
    auto read = MameDependencyReader::ReadText(text);
    REQUIRE_MESSAGE(read.has_value(), (read ? "" : read.error().ToString()));
    return std::move(*read);
}

} // namespace

TEST_CASE("a listxml is reduced to romof, ROM-bearing devices, BIOS and disk")
{
    const MameDependencies table = Read(ListXml);
    CHECK(table.Count() == 9);
    const MameMachine* parent = table.Find("ParentGame");
    REQUIRE(parent != nullptr);
    CHECK(parent->romof == "examplebios");
    CHECK(parent->hasRom);
    // plainchip has no ROMs: it is not kept as a device.
    CHECK(parent->devices == std::vector<std::string>{"chipa", "chipb"});
    const MameMachine* clone = table.Find("clonegame");
    REQUIRE(clone != nullptr);
    CHECK(clone->romof == "parentgame");
    CHECK(clone->devices == std::vector<std::string>{"chipa"});
    const MameMachine* bios = table.Find("examplebios");
    REQUIRE(bios != nullptr);
    CHECK(bios->isBios);
    CHECK(bios->hasDisk);
    // A nodump ROM or disk counts for nothing.
    const MameMachine* nodump = table.Find("nodumponly");
    REQUIRE(nodump != nullptr);
    CHECK_FALSE(nodump->hasRom);
    CHECK_FALSE(nodump->hasDisk);
    CHECK(table.Find("nothing") == nullptr);
    CHECK(table.notes.empty());
}

TEST_CASE("the closure follows romof chains and devices, each set once, never the machine itself")
{
    const MameDependencies table = Read(ListXml);
    // romof chain alone
    CHECK(table.Closure("clonegame", false) == std::vector<std::string>{"parentgame", "examplebios"});
    // with devices: the parent's devices, devices of devices, a device's own romof, and the cycle chipa -> chipc -> chipa ends
    const std::vector<std::string> all = table.Closure("clonegame", true);
    CHECK(all.size() == 6);
    for (const char* name : {"parentgame", "examplebios", "chipa", "chipb", "chipc", "chipbparent"})
    {
        CAPTURE(name);
        CHECK(std::count(all.begin(), all.end(), name) == 1);
    }
    CHECK(std::count(all.begin(), all.end(), "clonegame") == 0);
    // a cycle through the machine itself never lists it
    CHECK(table.Closure("chipa", true) == std::vector<std::string>{"chipc"});
    // unknown machine, no dependencies
    CHECK(table.Closure("unknown", true).empty());
    CHECK(table.Closure("examplebios", true).empty());
    CHECK(table.BiosHasDisk("examplebios"));
    CHECK_FALSE(table.BiosHasDisk("parentgame"));
    CHECK_FALSE(table.BiosHasDisk("unknown"));
}

TEST_CASE("a romof loop is cycle-safe")
{
    MameDependencies table;
    MameMachine a;
    a.romof = "b";
    MameMachine b;
    b.romof = "a";
    table.Add("a", a);
    table.Add("b", b);
    CHECK(table.Closure("a", false) == std::vector<std::string>{"b"});
}

TEST_CASE("a MAME style DAT is accepted, without device references (a note says so); other XML is refused")
{
    const MameDependencies dat = Read(R"(<?xml version="1.0"?>
<datafile><header><name>made up</name></header>
<machine name="Alpha" romof="Beta"><description>A</description><rom name="a.rom" size="1" crc="00000001"/></machine>
<game name="Beta" isbios="yes"><rom name="b.rom" size="1" crc="00000002"/></game>
</datafile>)");
    CHECK(dat.Count() == 2);
    CHECK(dat.Closure("alpha", true) == std::vector<std::string>{"beta"});
    REQUIRE(dat.notes.size() == 1);
    CHECK(dat.notes[0].find("no device references") != std::string::npos);

    const auto other = MameDependencyReader::ReadText("<gameList><game><path>./a.sfc</path></game></gameList>");
    REQUIRE_FALSE(other.has_value());
    CHECK(other.error().Message().find("not a MAME list") != std::string::npos);
    CHECK_FALSE(MameDependencyReader::ReadText("").has_value());
    CHECK_FALSE(MameDependencyReader::ReadText("<mame></mame>").has_value());
}

TEST_CASE("a damaged listxml keeps what was read and says so")
{
    const std::string cut = ListXml.substr(0, ListXml.find("<machine name=\"chipb\""));
    const MameDependencies table = Read(cut);
    CHECK(table.Find("parentgame") != nullptr);
    CHECK(table.Find("chipb") == nullptr);
    REQUIRE_FALSE(table.notes.empty());
}

namespace
{

// A generated listxml with `machines` machines (a tenth are parents with a BIOS and a device), written to a file.
std::uintmax_t WriteGenerated(const std::filesystem::path& file, int machines)
{
    std::ofstream out(file, std::ios::binary);
    out << "<?xml version=\"1.0\"?>\n<mame build=\"made up\">\n";
    out << "<machine name=\"gbios\" isbios=\"yes\"><rom name=\"b.rom\" size=\"1\" crc=\"00000001\"/><disk name=\"d\" sha1=\"00000000000000000000000000000000000000aa\"/></machine>\n";
    out << "<machine name=\"gdev\" isdevice=\"yes\"><rom name=\"d.rom\" size=\"1\" crc=\"00000002\"/></machine>\n";
    for (int i = 0; i < machines; ++i)
    {
        const std::string name = "g" + std::to_string(i);
        out << "<machine name=\"" << name << "\"" << (i % 10 != 0 ? " cloneof=\"g" + std::to_string(i - i % 10) + "\" romof=\"g" + std::to_string(i - i % 10) + "\"" : " romof=\"gbios\"") << ">\n";
        out << "\t<description>Made-up machine " << i << " &amp; friends</description>\n\t<year>1990</year>\n\t<manufacturer>Example Corp</manufacturer>\n";
        for (int r = 0; r < 8; ++r)
            out << "\t<rom name=\"" << name << "." << r << "\" size=\"65536\" crc=\"0000" << (1000 + r) << "\" sha1=\"0000000000000000000000000000000000000" << (100 + r) << "\" region=\"maincpu\" offset=\"0\"/>\n";
        out << "\t<device_ref name=\"gdev\"/>\n\t<chip type=\"cpu\" tag=\"maincpu\" name=\"Z80\" clock=\"4000000\"/>\n";
        out << "\t<display tag=\"screen\" type=\"raster\" rotate=\"0\" width=\"320\" height=\"240\" refresh=\"60.000000\" pixclock=\"6000000\" htotal=\"384\" hbend=\"0\" hbstart=\"320\" vtotal=\"264\" vbend=\"0\" vbstart=\"240\"/>\n";
        out << "\t<sound channels=\"2\"/>\n\t<input players=\"2\" coins=\"2\"><control type=\"joy\" player=\"1\" buttons=\"2\" ways=\"8\"/></input>\n";
        for (int d = 0; d < 4; ++d)
            out << "\t<dipswitch name=\"Switch " << d << "\" tag=\"DSW\" mask=\"1\"><dipvalue name=\"Off\" value=\"0\" default=\"yes\"/><dipvalue name=\"On\" value=\"1\"/></dipswitch>\n";
        out << "\t<driver status=\"good\" emulation=\"good\" savestate=\"supported\"/>\n</machine>\n";
    }
    out << "</mame>\n";
    out.close();
    return std::filesystem::file_size(file);
}

} // namespace

TEST_CASE("a large generated listxml is streamed")
{
    TestFolder folder("MameLarge");
    const std::filesystem::path file = folder.Path() / "mame.xml";
    const std::uintmax_t size = WriteGenerated(file, 20000);
    CHECK(size > 10u * 1024 * 1024);
    const auto read = MameDependencyReader::ReadFile(file);
    REQUIRE(read.has_value());
    CHECK(read->Count() == 20002);
    CHECK(read->Closure("g13", true) == std::vector<std::string>{"g10", "gdev", "gbios"});
    CHECK(read->BiosHasDisk("gbios"));
    // the cache returns the same table for the same file, and reads again when the file changed
    MameDependencyReader::ClearCache();
    const auto first = MameDependencyReader::ReadCached(file);
    const auto second = MameDependencyReader::ReadCached(file);
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(first->get() == second->get());
    WriteGenerated(file, 10);
    const auto third = MameDependencyReader::ReadCached(file);
    REQUIRE(third.has_value());
    CHECK((*third)->Count() == 12);
    MameDependencyReader::ClearCache();
}

TEST_CASE("reading a 250 MB listxml [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    TestFolder folder("MamePerf");
    const std::filesystem::path file = folder.Path() / "mame.xml";
    const std::uintmax_t size = WriteGenerated(file, 130000);
    const auto start = std::chrono::steady_clock::now();
    const auto read = MameDependencyReader::ReadFile(file);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    REQUIRE(read.has_value());
    const auto closureStart = std::chrono::steady_clock::now();
    std::size_t sets = 0;
    for (int i = 0; i < 100000; ++i)
        sets += read->Closure("g" + std::to_string(i), true).size();
    const double closure = std::chrono::duration<double>(std::chrono::steady_clock::now() - closureStart).count();
    std::printf("  listxml of %.0f MB, %zu machines: read %.2f s (%.0f MB/s); 100,000 closures (%zu sets): %.3f s\n", static_cast<double>(size) / (1024.0 * 1024.0), read->Count(),
                seconds, static_cast<double>(size) / (1024.0 * 1024.0) / seconds, sets, closure);
    CHECK(read->Count() == 130002);
}
