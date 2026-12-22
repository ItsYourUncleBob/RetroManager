#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Support/TestExt4Writer.h"

namespace RetroManagerTests
{

// One partition to put in a test disk.
struct TestPartition
{
    // The 16 bytes of the type GUID as they are stored on disk.
    std::vector<std::byte> typeGuidBytes;
    std::string name;
    std::vector<std::byte> bytes;
};

// A disk image and where its partitions are.
struct TestDisk
{
    std::vector<std::byte> bytes;
    std::uint64_t bootOffset = 0;
    std::uint64_t bootLength = 0;
    std::uint64_t shareOffset = 0;
    std::uint64_t shareLength = 0;
    std::uint64_t backupHeaderOffset = 0;
};

// Builds disk images for the tests: a GPT (protective MBR, primary header and entries, backup entries and header, with CRCs)
// around partitions that the caller supplies. Made up, a few megabytes at most; nothing here reads or writes anything but the
// path it is given.
class TestDiskImage
{
public:
    TestDiskImage() = delete;

    // The on-disk type GUID bytes of "basic data" (the FAT32 BOOT partition) and "Linux file system" (SHARE).
    static std::vector<std::byte> BasicDataTypeBytes();
    static std::vector<std::byte> LinuxTypeBytes();

    // The first sectors of a FAT32 volume with a plausible boot sector and nothing else: the stand-in for the BOOT partition (a real
    // FAT32 volume is at least 32 MB; the reader does not look inside it).
    static std::vector<std::byte> MakeBootPartition(std::size_t size = 512 * 1024);

    // A GPT disk with the partitions in order, each starting on a 1 MB boundary from sector 2048.
    static TestDisk BuildGpt(const std::vector<TestPartition>& partitions);

    // The usual test disk: the BOOT stand-in and the ext4 image as SHARE.
    static TestDisk BuildBatoceraLike(const TestExt4Image& share);

    // Writes the bytes to a file.
    static void WriteFile(const std::filesystem::path& path, const std::vector<std::byte>& bytes);
};

} // namespace RetroManagerTests
