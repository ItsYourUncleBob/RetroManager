#pragma once

#include <expected>
#include <optional>
#include <vector>

#include "Error.h"
#include "Sources/GptPartition.h"
#include "Sources/ImageFile.h"

namespace RetroManager
{

// The partition table of a disk image, read only (from the old GptTable; writing it is not ported). 512-byte sectors only.
//
// Read checks the signature, the header CRC, the position of the entry array and its CRC. When the primary header (LBA 1) is
// damaged it uses the backup header in the last sector of the file and notes that (UsedBackup, plus a warning in the log); when
// both are damaged the Error gives the reason for each.
class GptTable
{
public:
    static std::expected<GptTable, GenericData::Error> Read(const ImageFile& file);

    const Guid& DiskGuid() const { return m_diskGuid; }
    // The used entries in slot order.
    const std::vector<GptPartition>& Partitions() const { return m_partitions; }
    // True when the primary header was damaged and the backup was used.
    bool UsedBackup() const { return m_usedBackup; }

    // The first FAT32 (basic data) partition, or null.
    const GptPartition* BootPartition() const;
    // The first Linux file system partition, or null.
    const GptPartition* SharePartition() const;
    // The first partition of the type, or null.
    const GptPartition* FindByType(const Guid& type) const;

private:
    // Parses the header at `lba` and the entry array it points to.
    static std::expected<GptTable, GenericData::Error> ReadHeaderAt(const ImageFile& file, std::uint64_t lba);

    Guid m_diskGuid;
    std::vector<GptPartition> m_partitions;
    bool m_usedBackup = false;
};

} // namespace RetroManager
