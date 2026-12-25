#include "Support/TestDatFiles.h"

#include <format>
#include <fstream>

namespace RetroManagerTests
{

namespace
{

std::string Escape(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        switch (c)
        {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        default: result += c;
        }
    }
    return result;
}

std::string RomNameOf(const TestDatEntry& entry)
{
    return entry.romName.empty() ? entry.name + ".bin" : entry.romName;
}

} // namespace

void TestDatFiles::WriteRaw(const std::filesystem::path& file, const std::string& text)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void TestDatFiles::WriteXml(const std::filesystem::path& file, const std::string& header, const std::vector<TestDatEntry>& entries, bool machines)
{
    std::string text = "<?xml version=\"1.0\"?>\n<datafile>\n  <header>\n    <name>" + Escape(header) + "</name>\n  </header>\n";
    const char* tag = machines ? "machine" : "game";
    for (const TestDatEntry& entry : entries)
    {
        text += std::format("  <{} name=\"{}\">\n    <description>{}</description>\n", tag, Escape(entry.name), Escape(entry.description.empty() ? entry.name : entry.description));
        text += std::format("    <rom name=\"{}\" size=\"{}\"", Escape(RomNameOf(entry)), entry.size);
        if (!entry.crc32.empty())
            text += " crc=\"" + entry.crc32 + "\"";
        if (!entry.md5.empty())
            text += " md5=\"" + entry.md5 + "\"";
        if (!entry.sha1.empty())
            text += " sha1=\"" + entry.sha1 + "\"";
        text += "/>\n  </" + std::string(tag) + ">\n";
    }
    text += "</datafile>\n";
    WriteRaw(file, text);
}

void TestDatFiles::WriteText(const std::filesystem::path& file, const std::string& header, const std::vector<TestDatEntry>& entries)
{
    std::string text = "clrmamepro (\n\tname \"" + header + "\"\n\tversion 1\n)\n\n";
    for (const TestDatEntry& entry : entries)
    {
        text += "game (\n\tname \"" + entry.name + "\"\n\tdescription \"" + (entry.description.empty() ? entry.name : entry.description) + "\"\n";
        text += std::format("\trom ( name \"{}\" size {}", RomNameOf(entry), entry.size);
        if (!entry.crc32.empty())
            text += " crc " + entry.crc32;
        if (!entry.md5.empty())
            text += " md5 " + entry.md5;
        if (!entry.sha1.empty())
            text += " sha1 " + entry.sha1;
        text += " )\n)\n\n";
    }
    WriteRaw(file, text);
}

std::string TestDatFiles::Sha1(std::uint64_t n)
{
    return std::format("{:040x}", n);
}

std::string TestDatFiles::Md5(std::uint64_t n)
{
    return std::format("{:032x}", n);
}

std::string TestDatFiles::Crc32(std::uint64_t n)
{
    return std::format("{:08x}", n);
}

} // namespace RetroManagerTests
