#include "Sources/GptTable.h"

#include <array>
#include <cstring>
#include <format>

#include "Log.h"
#include "Sources/CheckedMath.h"
#include "Crc32.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::Log;

namespace
{

std::uint32_t ComputeCrc32(std::span<const std::byte> bytes)
{
    GenericData::Crc32 crc;
    crc.Update(bytes);
    return crc.Final();
}

// The on-disk header (UEFI specification 5.3.2); only the fields used are named.
#pragma pack(push, 1)
struct RawHeader
{
    std::uint8_t signature[8];
    std::uint32_t revision;
    std::uint32_t headerSize;
    std::uint32_t headerCrc32;
    std::uint32_t reserved;
    std::uint64_t myLba;
    std::uint64_t alternateLba;
    std::uint64_t firstUsableLba;
    std::uint64_t lastUsableLba;
    std::uint8_t diskGuid[16];
    std::uint64_t entryArrayLba;
    std::uint32_t entryCount;
    std::uint32_t entrySize;
    std::uint32_t entryArrayCrc32;
};

struct RawEntry
{
    std::uint8_t typeGuid[16];
    std::uint8_t partitionGuid[16];
    std::uint64_t startLba;
    std::uint64_t endLba;
    std::uint64_t attributes;
    std::uint16_t name[36];
};
#pragma pack(pop)

static_assert(sizeof(RawHeader) == 92);
static_assert(sizeof(RawEntry) == 128);

constexpr std::uint32_t MaxEntryCount = 4096;
constexpr std::uint32_t MaxEntrySize = 1024;
// Sector counts and positions above this could not be a disk.
constexpr std::uint64_t MaxLba = std::uint64_t{1} << 53;

// UTF-16 to UTF-8; an unpaired surrogate becomes U+FFFD.
std::string NameToUtf8(const std::uint16_t* units, std::size_t count)
{
    std::string out;
    for (std::size_t i = 0; i < count && units[i] != 0; ++i)
    {
        std::uint32_t cp = units[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < count && units[i + 1] >= 0xDC00 && units[i + 1] < 0xE000)
        {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (units[i + 1] - 0xDC00u);
            ++i;
        }
        else if (cp >= 0xD800 && cp < 0xE000)
        {
            cp = 0xFFFD;
        }
        if (cp < 0x80)
        {
            out += static_cast<char>(cp);
        }
        else if (cp < 0x800)
        {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000)
        {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

} // namespace

std::expected<GptTable, Error> GptTable::ReadHeaderAt(const ImageFile& file, std::uint64_t lba)
{
    const std::optional<std::uint64_t> headerOffset = CheckedMath::Multiply(lba, GptPartition::SectorSize);
    if (!headerOffset)
        return std::unexpected(Error(std::format("header position LBA {} is not valid", lba)));

    std::array<std::byte, GptPartition::SectorSize> sector{};
    if (std::expected<void, Error> read = file.Read(*headerOffset, sector); !read)
        return std::unexpected(Error(std::format("cannot read the header at LBA {}: {}", lba, read.error().Message())));

    RawHeader header;
    std::memcpy(&header, sector.data(), sizeof(header));
    if (std::memcmp(header.signature, "EFI PART", 8) != 0)
        return std::unexpected(Error(std::format("no 'EFI PART' signature at LBA {}", lba)));
    if (header.headerSize < sizeof(RawHeader) || header.headerSize > sector.size())
        return std::unexpected(Error(std::format("header at LBA {} has an invalid size ({})", lba, header.headerSize)));

    // The header CRC is computed over headerSize bytes with the CRC field itself zero.
    std::array<std::byte, GptPartition::SectorSize> forCrc = sector;
    std::memset(forCrc.data() + offsetof(RawHeader, headerCrc32), 0, sizeof(header.headerCrc32));
    if (ComputeCrc32(std::span<const std::byte>(forCrc.data(), header.headerSize)) != header.headerCrc32)
        return std::unexpected(Error(std::format("header at LBA {} fails its CRC check", lba)));
    if (header.myLba != lba)
        return std::unexpected(Error(std::format("header at LBA {} says it is at LBA {}", lba, header.myLba)));

    if (header.entryCount == 0 || header.entryCount > MaxEntryCount)
        return std::unexpected(Error(std::format("header at LBA {} has an invalid entry count ({})", lba, header.entryCount)));
    if (header.entrySize < sizeof(RawEntry) || header.entrySize > MaxEntrySize || header.entrySize % 8 != 0)
        return std::unexpected(Error(std::format("header at LBA {} has an invalid entry size ({})", lba, header.entrySize)));
    if (header.entryArrayLba >= MaxLba)
        return std::unexpected(Error(std::format("header at LBA {} has an invalid entry array position", lba)));

    const std::uint64_t arrayBytes = static_cast<std::uint64_t>(header.entryCount) * header.entrySize;
    std::vector<std::byte> array(static_cast<std::size_t>(arrayBytes));
    if (std::expected<void, Error> read = file.Read(header.entryArrayLba * GptPartition::SectorSize, array); !read)
        return std::unexpected(Error(std::format("cannot read the partition entries of the header at LBA {}: {}", lba, read.error().Message())));
    if (ComputeCrc32(array) != header.entryArrayCrc32)
        return std::unexpected(Error(std::format("the partition entries of the header at LBA {} fail their CRC check", lba)));

    GptTable table;
    table.m_diskGuid = Guid::FromBytes(std::span<const std::byte, 16>(reinterpret_cast<const std::byte*>(header.diskGuid), 16));
    for (std::uint32_t slot = 0; slot < header.entryCount; ++slot)
    {
        RawEntry raw;
        std::memcpy(&raw, array.data() + static_cast<std::size_t>(slot) * header.entrySize, sizeof(raw));
        GptPartition entry;
        entry.slot = slot;
        entry.typeGuid = Guid::FromBytes(std::span<const std::byte, 16>(reinterpret_cast<const std::byte*>(raw.typeGuid), 16));
        if (entry.typeGuid.IsZero())
            continue;
        entry.partitionGuid = Guid::FromBytes(std::span<const std::byte, 16>(reinterpret_cast<const std::byte*>(raw.partitionGuid), 16));
        entry.startLba = raw.startLba;
        entry.endLba = raw.endLba;
        entry.attributes = raw.attributes;
        entry.name = NameToUtf8(raw.name, 36);
        if (entry.endLba < entry.startLba || entry.endLba >= MaxLba)
            return std::unexpected(Error(std::format("partition entry {} (LBA {} to {}) is not valid", slot, entry.startLba, entry.endLba)));
        table.m_partitions.push_back(std::move(entry));
    }
    return table;
}

std::expected<GptTable, Error> GptTable::Read(const ImageFile& file)
{
    std::expected<GptTable, Error> primary = ReadHeaderAt(file, 1);
    if (primary)
        return primary;

    const std::uint64_t sectors = file.Size() / GptPartition::SectorSize;
    if (sectors >= 2)
    {
        std::expected<GptTable, Error> backup = ReadHeaderAt(file, sectors - 1);
        if (backup)
        {
            Log::Warning() << "The primary GPT of '" << file.Path() << "' is damaged (" << primary.error().Message()
                           << "); using the backup GPT";
            backup->m_usedBackup = true;
            return backup;
        }
        return std::unexpected(Error(std::format("not a GPT disk image: primary GPT: {}; backup GPT: {}", primary.error().Message(),
                                                 backup.error().Message())));
    }
    return std::unexpected(Error(std::format("not a GPT disk image: primary GPT: {}", primary.error().Message())));
}

const GptPartition* GptTable::FindByType(const Guid& type) const
{
    for (const GptPartition& partition : m_partitions)
    {
        if (partition.typeGuid == type)
            return &partition;
    }
    return nullptr;
}

const GptPartition* GptTable::BootPartition() const
{
    return FindByType(Guid::BasicDataType());
}

const GptPartition* GptTable::SharePartition() const
{
    return FindByType(Guid::LinuxFileSystemType());
}

} // namespace RetroManager
