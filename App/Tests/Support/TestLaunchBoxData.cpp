#include "Support/TestLaunchBoxData.h"

#include <fstream>

#include "Support/TestBytes.h"
#include "Support/TestZipWriter.h"

namespace RetroManagerTests
{

namespace
{

std::string Game(int id, const std::string& name, const std::string& platform)
{
    return "  <Game><Name>" + name + "</Name><DatabaseID>" + std::to_string(id) + "</DatabaseID><Platform>" + platform + "</Platform></Game>\n";
}

std::string Alt(int id, const std::string& name)
{
    return "  <GameAlternateName><AlternateName>" + name + "</AlternateName><DatabaseID>" + std::to_string(id) + "</DatabaseID></GameAlternateName>\n";
}

std::string Image(int id, const std::string& file, const std::string& type, const std::string& region, const std::string& crc)
{
    std::string text = "  <GameImage><DatabaseID>" + std::to_string(id) + "</DatabaseID><FileName>" + file + "</FileName><Type>" + type + "</Type>";
    if (!region.empty())
        text += "<Region>" + region + "</Region>";
    if (!crc.empty())
        text += "<CRC32>" + crc + "</CRC32>";
    return text + "</GameImage>\n";
}

} // namespace

std::string TestLaunchBoxData::MetadataXml()
{
    std::string xml = "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n";
    xml += "  <Game><Name>Mystic Quest</Name><Overview>Made-up text &amp; more</Overview><DatabaseID>1</DatabaseID><Platform>Test Console</Platform></Game>\n";
    xml += Game(2, "Mystic Quest: Dark Tower", "Test Console");
    xml += Game(3, "Popeye (Fruit Machine)", "Arcade");
    xml += Game(4, "Popeye (Nintendo)", "Arcade");
    xml += Game(6, "Star Raiders (Europe)", "Test Console");
    xml += Game(5, "Star Raiders", "Test Console");
    xml += Game(7, "Cosmic Pinball", "Arcade");
    xml += Game(8, "Dragon Drop", "Arcade");
    xml += Game(9, "Mystic Quest", "Other Console");
    xml += "  <Emulator><Name>Made-up Emulator</Name></Emulator>\n";
    xml += Alt(4, "Popeye");
    xml += Alt(1, "Mystery Journey");
    xml += Alt(2, "Quest (Alt)");
    xml += Alt(999, "Lost Alias");
    // Images of game 1 (out of order with the others, grouped by the index).
    xml += Image(1, "a1.png", "Box - Front", "Europe", "111");
    xml += Image(2, "d1.png", "Box - Back - Reconstructed", "North America", "");
    xml += Image(1, "a2.png", "Box - Front", "North America", "222");
    xml += Image(1, "a3.jpg", "Box - Front", "", "");
    xml += Image(1, "a4.png", "Box - Front - Reconstructed", "North America", "444");
    xml += Image(1, "a5.png", "Box - Front", "United States", "4294967295");
    xml += Image(1, "b1.png", "Clear Logo", "Japan", "555");
    xml += Image(1, "c1.png", "Screenshot - Gameplay", "World", "666");
    xml += Image(3, "m1.png", "Arcade - Marquee", "World", "");
    xml += Image(4, "m2.png", "Arcade - Marquee", "", "777");
    xml += Image(77, "x1.png", "Box - Front", "", "");
    xml += Image(1, "bad name.png", "Disc", "Europe", "not-a-number");
    xml += Image(0, "zero.png", "Disc", "", "");
    xml += "</LaunchBox>\n";
    return xml;
}

std::string TestLaunchBoxData::FilesXml()
{
    return "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n"
           "  <File><Platform>Arcade</Platform><FileName>Dragdrop</FileName><GameName>Dragon Drop (World set 1)</GameName></File>\n"
           "  <File><Platform>Arcade</Platform><FileName>popeye</FileName><GameName>Popeye</GameName></File>\n"
           "  <File><Platform>Arcade</Platform><FileName>nogame</FileName><GameName>Not In The Dump</GameName></File>\n"
           "  <File><Platform>Test Console</Platform><FileName>other</FileName><GameName>Mystic Quest</GameName></File>\n"
           "</LaunchBox>\n";
}

std::string TestLaunchBoxData::MameXml()
{
    return "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n  <MameFile><FileName>dragdrop</FileName><Name>Dragon Drop (World set 1)</Name></MameFile>\n</LaunchBox>\n";
}

void TestLaunchBoxData::Write(const std::filesystem::path& folder)
{
    std::filesystem::create_directories(folder);
    const std::pair<const char*, std::string> files[] = {{"Metadata.xml", MetadataXml()}, {"Mame.xml", MameXml()}, {"Files.xml", FilesXml()}};
    for (const auto& [name, text] : files)
    {
        std::ofstream out(folder / name, std::ios::binary | std::ios::trunc);
        out << text;
    }
}

std::vector<std::byte> TestLaunchBoxData::Zip()
{
    std::vector<TestZipItem> items;
    items.push_back(TestZipItem{"Metadata.xml", TestBytes::FromText(MetadataXml()), false, true});
    items.push_back(TestZipItem{"Mame.xml", TestBytes::FromText(MameXml()), false, false});
    items.push_back(TestZipItem{"Files.xml", TestBytes::FromText(FilesXml()), false, true});
    return TestZipWriter::Build(items);
}

std::string TestLaunchBoxData::ZipText()
{
    return TestBytes::ToText(Zip());
}

} // namespace RetroManagerTests
