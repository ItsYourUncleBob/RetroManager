#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace RetroManagerTests
{

// One made-up entry of a DAT file written by TestDatFiles.
struct TestDatEntry
{
    std::string name;
    std::string description;
    std::string romName;
    std::uint64_t size = 1024;
    std::string crc32;
    std::string md5;
    std::string sha1;
};

// Writes made-up DAT files, in both forms, and made-up hash text.
class TestDatFiles
{
public:
    TestDatFiles() = delete;

    // A Logiqx XML DAT (No-Intro / MAME style). An empty `romName` is `name` + ".bin".
    static void WriteXml(const std::filesystem::path& file, const std::string& header, const std::vector<TestDatEntry>& entries, bool machines = false);
    // A clrmamepro text DAT (the libretro database's form).
    static void WriteText(const std::filesystem::path& file, const std::string& header, const std::vector<TestDatEntry>& entries);
    static void WriteRaw(const std::filesystem::path& file, const std::string& text);

    // Lower-case hex text of the given width made from a number: Sha1(7) is 39 zeros and a 7.
    static std::string Sha1(std::uint64_t n);
    static std::string Md5(std::uint64_t n);
    static std::string Crc32(std::uint64_t n);
};

} // namespace RetroManagerTests
