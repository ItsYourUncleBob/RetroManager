// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <vector>

#include "Sources/Crc32.h"
#include "Sources/GptTable.h"
#include "Sources/ImageFile.h"
#include "Support/TestBytes.h"
#include "Support/TestDiskImage.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

TestDisk MakeDisk()
{
    std::vector<TestPartition> partitions(2);
    partitions[0].typeGuidBytes = TestDiskImage::BasicDataTypeBytes();
    partitions[0].name = "BOOT";
    partitions[0].bytes = TestDiskImage::MakeBootPartition(64 * 1024);
    partitions[1].typeGuidBytes = TestDiskImage::LinuxTypeBytes();
    partitions[1].name = "SHARE";
    partitions[1].bytes = TestBytes::Pattern(96 * 1024, 7);
    return TestDiskImage::BuildGpt(partitions);
}

std::expected<GptTable, GenericData::Error> ReadFrom(const TestFolder& folder, const std::vector<std::byte>& bytes)
{
    const std::filesystem::path path = folder.Path() / "Disk.img";
    TestDiskImage::WriteFile(path, bytes);
    auto file = ImageFile::Open(path);
    REQUIRE(file.has_value());
    return GptTable::Read(**file);
}

} // namespace

TEST_CASE("GptTable reads the partitions of a disk")
{
    TestFolder folder("GptRead");
    const TestDisk disk = MakeDisk();
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE(table.has_value());
    CHECK_FALSE(table->UsedBackup());
    REQUIRE(table->Partitions().size() == 2);

    const GptPartition& boot = table->Partitions()[0];
    CHECK(boot.slot == 0);
    CHECK(boot.name == "BOOT");
    CHECK(boot.startLba == 2048);
    CHECK(boot.ByteOffset() == disk.bootOffset);
    CHECK(boot.ByteLength() == disk.bootLength);
    CHECK(boot.IsBootPartition());
    CHECK_FALSE(boot.IsSharePartition());
    CHECK(boot.typeGuid.ToString() == "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7");

    const GptPartition& share = table->Partitions()[1];
    CHECK(share.slot == 1);
    CHECK(share.name == "SHARE");
    CHECK(share.ByteOffset() == disk.shareOffset);
    CHECK(share.ByteLength() == disk.shareLength);
    CHECK(share.IsSharePartition());
    CHECK(share.typeGuid.ToString() == "0FC63DAF-8483-4772-8E79-3D69D8477DE4");
    CHECK(share.partitionGuid != boot.partitionGuid);
    // Both start on a 1 MB boundary.
    CHECK(share.startLba % 2048 == 0);
}

TEST_CASE("GptTable finds partitions by type")
{
    TestFolder folder("GptFind");
    const auto table = ReadFrom(folder, MakeDisk().bytes);
    REQUIRE(table.has_value());
    REQUIRE(table->BootPartition() != nullptr);
    REQUIRE(table->SharePartition() != nullptr);
    CHECK(table->BootPartition()->name == "BOOT");
    CHECK(table->SharePartition()->name == "SHARE");
    CHECK(table->FindByType(Guid{1, 2, 3, {4, 5, 6, 7, 8, 9, 10, 11}}) == nullptr);
    CHECK_FALSE(table->DiskGuid().IsZero());
}

TEST_CASE("GptTable uses the backup when the primary header is damaged")
{
    TestFolder folder("GptBackup");
    TestDisk disk = MakeDisk();
    disk.bytes[512 + 40] ^= std::byte{0x01}; // first usable LBA in the primary header: its CRC no longer matches
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE(table.has_value());
    CHECK(table->UsedBackup());
    REQUIRE(table->Partitions().size() == 2);
    CHECK(table->Partitions()[1].name == "SHARE");
    CHECK(table->Partitions()[1].ByteOffset() == disk.shareOffset);
}

TEST_CASE("GptTable uses the backup when the primary partition entries are damaged")
{
    TestFolder folder("GptBackupEntries");
    TestDisk disk = MakeDisk();
    disk.bytes[2 * 512 + 100] ^= std::byte{0x40}; // inside the partition name of entry 0
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE(table.has_value());
    CHECK(table->UsedBackup());
    CHECK(table->Partitions()[0].name == "BOOT");
}

TEST_CASE("GptTable ignores a damaged backup while the primary is good")
{
    TestFolder folder("GptBackupBad");
    TestDisk disk = MakeDisk();
    disk.bytes[disk.backupHeaderOffset + 20] ^= std::byte{0xFF};
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE(table.has_value());
    CHECK_FALSE(table->UsedBackup());
}

TEST_CASE("GptTable fails cleanly when both headers are damaged")
{
    TestFolder folder("GptBothBad");
    TestDisk disk = MakeDisk();
    disk.bytes[512 + 40] ^= std::byte{0x01};
    disk.bytes[disk.backupHeaderOffset + 40] ^= std::byte{0x01};
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE_FALSE(table.has_value());
    const std::string message(table.error().Message());
    CHECK(message.find("primary GPT") != std::string::npos);
    CHECK(message.find("backup GPT") != std::string::npos);
    CHECK(message.find("CRC") != std::string::npos);
}

TEST_CASE("GptTable rejects data that is not a GPT")
{
    TestFolder folder("GptNot");
    CHECK_FALSE(ReadFrom(folder, std::vector<std::byte>(64 * 1024)).has_value());
    // Smaller than a header, and empty.
    CHECK_FALSE(ReadFrom(folder, std::vector<std::byte>(100)).has_value());
    CHECK_FALSE(ReadFrom(folder, std::vector<std::byte>()).has_value());
}

TEST_CASE("GptTable fails cleanly on a truncated image")
{
    TestFolder folder("GptTruncated");
    TestDisk disk = MakeDisk();
    // Cut inside the primary entry array: the backup is gone with the end of the file.
    disk.bytes.resize(20 * 512);
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE_FALSE(table.has_value());
    CHECK(table.error().Message().find("primary GPT") != std::string_view::npos);
    // Cut after the primary table but before the backup: the primary is still read.
    TestDisk longer = MakeDisk();
    longer.bytes.resize(longer.bytes.size() - 20 * 512);
    const auto primaryOnly = ReadFrom(folder, longer.bytes);
    REQUIRE(primaryOnly.has_value());
    CHECK_FALSE(primaryOnly->UsedBackup());
}

TEST_CASE("GptTable rejects an entry that ends before it starts, even with a valid CRC")
{
    TestFolder folder("GptBadEntry");
    TestDisk disk = MakeDisk();
    // Entry 0: swap start and end, then fix the entry array CRC and the header CRC of the primary and break the backup, so the
    // outcome is decided by the entry check alone.
    std::span<std::byte> image(disk.bytes);
    TestBytes::Put64(image, 2 * 512 + 32, 5000);
    TestBytes::Put64(image, 2 * 512 + 40, 100);
    TestBytes::Put32(image, 512 + 88, Crc32::Compute(image.subspan(2 * 512, 128 * 128)));
    TestBytes::Put32(image, 512 + 16, 0);
    TestBytes::Put32(image, 512 + 16, Crc32::Compute(image.subspan(512, 92)));
    disk.bytes[disk.backupHeaderOffset + 40] ^= std::byte{0x01};
    const auto table = ReadFrom(folder, disk.bytes);
    REQUIRE_FALSE(table.has_value());
    CHECK(table.error().Message().find("not valid") != std::string_view::npos);
}
