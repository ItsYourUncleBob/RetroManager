#include "Support/TestDiskImage.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

#include "Sources/Crc32.h"
#include "Support/TestBytes.h"

namespace RetroManagerTests
{

namespace
{

constexpr std::size_t SectorSize = 512;
constexpr std::uint32_t EntryCount = 128;
constexpr std::uint32_t EntrySize = 128;
constexpr std::uint64_t EntrySectors = EntryCount * EntrySize / SectorSize; // 32
constexpr std::uint64_t FirstPartitionLba = 2048;

std::uint64_t RoundUp(std::uint64_t value, std::uint64_t multiple)
{
    return (value + multiple - 1) / multiple * multiple;
}

// UEFI specification 5.3.2, the header at the start of its sector.
void WriteHeader(std::span<std::byte> sector, std::uint64_t myLba, std::uint64_t alternateLba, std::uint64_t firstUsable, std::uint64_t lastUsable,
                 std::uint64_t entryLba, std::uint32_t entryCrc)
{
    constexpr std::string_view signature = "EFI PART";
    for (std::size_t i = 0; i < signature.size(); ++i)
        sector[i] = static_cast<std::byte>(signature[i]);
    TestBytes::Put32(sector, 8, 0x00010000);
    TestBytes::Put32(sector, 12, 92);
    TestBytes::Put32(sector, 16, 0); // header CRC, filled in below
    TestBytes::Put64(sector, 24, myLba);
    TestBytes::Put64(sector, 32, alternateLba);
    TestBytes::Put64(sector, 40, firstUsable);
    TestBytes::Put64(sector, 48, lastUsable);
    for (std::size_t i = 0; i < 16; ++i)
        sector[56 + i] = static_cast<std::byte>(0xD0 + i); // the disk GUID
    TestBytes::Put64(sector, 72, entryLba);
    TestBytes::Put32(sector, 80, EntryCount);
    TestBytes::Put32(sector, 84, EntrySize);
    TestBytes::Put32(sector, 88, entryCrc);
    TestBytes::Put32(sector, 16, RetroManager::Crc32::Compute(sector.first(92)));
}

} // namespace

std::vector<std::byte> TestDiskImage::BasicDataTypeBytes()
{
    // EBD0A0A2-B9E5-4433-87C0-68B6B72699C7 in mixed-endian storage.
    const unsigned char bytes[16] = {0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44, 0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7};
    return std::vector<std::byte>(reinterpret_cast<const std::byte*>(bytes), reinterpret_cast<const std::byte*>(bytes) + 16);
}

std::vector<std::byte> TestDiskImage::LinuxTypeBytes()
{
    // 0FC63DAF-8483-4772-8E79-3D69D8477DE4 in mixed-endian storage.
    const unsigned char bytes[16] = {0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47, 0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4};
    return std::vector<std::byte>(reinterpret_cast<const std::byte*>(bytes), reinterpret_cast<const std::byte*>(bytes) + 16);
}

std::vector<std::byte> TestDiskImage::MakeBootPartition(std::size_t size)
{
    std::vector<std::byte> bytes(size);
    // FAT32 boot sector (Microsoft FAT specification): jump, OEM name, BPB, extended BPB, signature.
    bytes[0] = std::byte{0xEB};
    bytes[1] = std::byte{0x58};
    bytes[2] = std::byte{0x90};
    constexpr std::string_view oem = "MSWIN4.1";
    for (std::size_t i = 0; i < oem.size(); ++i)
        bytes[3 + i] = static_cast<std::byte>(oem[i]);
    TestBytes::Put16(bytes, 11, 512);  // bytes per sector
    bytes[13] = std::byte{1};          // sectors per cluster
    TestBytes::Put16(bytes, 14, 32);   // reserved sectors
    bytes[16] = std::byte{2};          // number of FATs
    bytes[21] = std::byte{0xF8};       // media
    TestBytes::Put32(bytes, 32, static_cast<std::uint32_t>(size / 512)); // total sectors
    TestBytes::Put32(bytes, 36, 8);    // sectors per FAT
    TestBytes::Put32(bytes, 44, 2);    // root cluster
    constexpr std::string_view label = "BOOT       FAT32   ";
    for (std::size_t i = 0; i < label.size(); ++i)
        bytes[71 + i] = static_cast<std::byte>(label[i]);
    bytes[510] = std::byte{0x55};
    bytes[511] = std::byte{0xAA};
    return bytes;
}

TestDisk TestDiskImage::BuildGpt(const std::vector<TestPartition>& partitions)
{
    TestDisk disk;
    std::uint64_t nextLba = FirstPartitionLba;
    std::vector<std::byte> entries(EntryCount * EntrySize);
    std::vector<std::uint64_t> starts;
    for (std::size_t i = 0; i < partitions.size(); ++i)
    {
        const TestPartition& partition = partitions[i];
        const std::uint64_t sectors = RoundUp(partition.bytes.size(), SectorSize) / SectorSize;
        const std::uint64_t start = nextLba;
        const std::uint64_t end = start + sectors - 1;
        starts.push_back(start);
        nextLba = RoundUp(end + 1, 2048);

        std::span<std::byte> entry(entries.data() + i * EntrySize, EntrySize);
        std::copy(partition.typeGuidBytes.begin(), partition.typeGuidBytes.end(), entry.begin());
        for (std::size_t g = 0; g < 16; ++g)
            entry[16 + g] = static_cast<std::byte>(0x10 * (i + 1) + g); // the partition GUID
        TestBytes::Put64(entry, 32, start);
        TestBytes::Put64(entry, 40, end);
        for (std::size_t c = 0; c < partition.name.size() && c < 36; ++c)
            TestBytes::Put16(entry, 56 + 2 * c, static_cast<unsigned char>(partition.name[c])); // ASCII names only
    }
    const std::uint64_t lastPartitionEnd = starts.empty() ? FirstPartitionLba : nextLba;
    const std::uint64_t totalSectors = lastPartitionEnd + EntrySectors + 1;
    const std::uint64_t lastLba = totalSectors - 1;
    const std::uint64_t backupEntriesLba = totalSectors - 1 - EntrySectors;
    const std::uint32_t entryCrc = RetroManager::Crc32::Compute(entries);

    disk.bytes.assign(static_cast<std::size_t>(totalSectors * SectorSize), std::byte{0});
    std::vector<std::byte>& image = disk.bytes;

    // Protective MBR: one partition of type 0xEE covering the disk, boot signature.
    std::span<std::byte> mbr(image.data(), SectorSize);
    mbr[446 + 4] = std::byte{0xEE};
    TestBytes::Put32(mbr, 446 + 8, 1);
    TestBytes::Put32(mbr, 446 + 12, static_cast<std::uint32_t>(std::min<std::uint64_t>(lastLba, 0xFFFFFFFFu)));
    mbr[510] = std::byte{0x55};
    mbr[511] = std::byte{0xAA};

    WriteHeader(std::span<std::byte>(image.data() + SectorSize, SectorSize), 1, lastLba, 2 + EntrySectors, backupEntriesLba - 1, 2, entryCrc);
    std::copy(entries.begin(), entries.end(), image.begin() + 2 * SectorSize);
    std::copy(entries.begin(), entries.end(), image.begin() + static_cast<std::ptrdiff_t>(backupEntriesLba * SectorSize));
    WriteHeader(std::span<std::byte>(image.data() + lastLba * SectorSize, SectorSize), lastLba, 1, 2 + EntrySectors, backupEntriesLba - 1,
                backupEntriesLba, entryCrc);
    disk.backupHeaderOffset = lastLba * SectorSize;

    for (std::size_t i = 0; i < partitions.size(); ++i)
    {
        std::copy(partitions[i].bytes.begin(), partitions[i].bytes.end(), image.begin() + static_cast<std::ptrdiff_t>(starts[i] * SectorSize));
        if (i == 0)
        {
            disk.bootOffset = starts[i] * SectorSize;
            disk.bootLength = RoundUp(partitions[i].bytes.size(), SectorSize);
        }
        if (i == 1)
        {
            disk.shareOffset = starts[i] * SectorSize;
            disk.shareLength = RoundUp(partitions[i].bytes.size(), SectorSize);
        }
    }
    return disk;
}

TestDisk TestDiskImage::BuildBatoceraLike(const TestExt4Image& share)
{
    std::vector<TestPartition> partitions(2);
    partitions[0].typeGuidBytes = BasicDataTypeBytes();
    partitions[0].name = "BOOT";
    partitions[0].bytes = MakeBootPartition();
    partitions[1].typeGuidBytes = LinuxTypeBytes();
    partitions[1].name = "SHARE";
    partitions[1].bytes = share.bytes;
    return BuildGpt(partitions);
}

void TestDiskImage::WriteFile(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("cannot write the test image");
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace RetroManagerTests
