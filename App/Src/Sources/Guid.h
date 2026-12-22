#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace RetroManager
{

// A GUID as stored in a GPT (mixed-endian per the UEFI specification: the first three fields little-endian, the last eight bytes as
// they are). From the old Guid, without the random generator (nothing here creates a disk).
struct Guid
{
    std::uint32_t data1 = 0;
    std::uint16_t data2 = 0;
    std::uint16_t data3 = 0;
    std::array<std::uint8_t, 8> data4{};

    bool operator==(const Guid& other) const = default;

    bool IsZero() const { return *this == Guid{}; }

    // Reads 16 on-disk bytes.
    static Guid FromBytes(std::span<const std::byte, 16> bytes);
    // Writes the 16 on-disk bytes.
    void ToBytes(std::span<std::byte, 16> bytes) const;
    // "0FC63DAF-8483-4772-8E79-3D69D8477DE4", upper case.
    std::string ToString() const;

    // The type GUID of a Linux file system partition (what the SHARE partition has).
    static Guid LinuxFileSystemType();
    // The type GUID of a "basic data" partition (what the FAT32 BOOT partition has).
    static Guid BasicDataType();
};

} // namespace RetroManager
