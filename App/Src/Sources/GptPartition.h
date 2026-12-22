#pragma once

#include <cstdint>
#include <string>

#include "Sources/Guid.h"

namespace RetroManager
{

// One used entry of the GPT partition array (from the old GptPartitionEntry). Sectors are 512 bytes.
struct GptPartition
{
    static constexpr std::uint64_t SectorSize = 512;

    // Position in the entry array, from 0 (empty entries are skipped but still count).
    std::uint32_t slot = 0;
    Guid typeGuid;
    Guid partitionGuid;
    std::uint64_t startLba = 0;
    // Inclusive.
    std::uint64_t endLba = 0;
    std::uint64_t attributes = 0;
    // The UTF-16 name converted to UTF-8.
    std::string name;

    // FAT32 BOOT partition of a Batocera image (basic data type).
    bool IsBootPartition() const { return typeGuid == Guid::BasicDataType(); }
    // Linux file system partition: the SHARE partition (ext4) of a Batocera image.
    bool IsSharePartition() const { return typeGuid == Guid::LinuxFileSystemType(); }

    // The table reader rejects entries where these would not fit in 63 bits.
    std::uint64_t ByteOffset() const { return startLba * SectorSize; }
    std::uint64_t ByteLength() const { return (endLba - startLba + 1) * SectorSize; }
};

} // namespace RetroManager
