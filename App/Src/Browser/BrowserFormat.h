#pragma once

#include <cstdint>
#include <string>

#include "Sources/FileEntry.h"
#include "Sources/GptPartition.h"

namespace RetroManager
{

// Text for the sizes and dates the browser shows.
class BrowserFormat
{
public:
    BrowserFormat() = delete;

    // "0 B", "512 B", "1.5 KB", "3.2 MB", "1.0 GB" (powers of 1024).
    [[nodiscard]] static std::string Size(std::uint64_t bytes);
    // "2025-12-22 14:30" (UTC); empty for 0 (unknown).
    [[nodiscard]] static std::string Time(std::int64_t secondsSince1970);
    // The details of an entry for the preview: name, path, kind, size, date, link target and link state, one per line.
    [[nodiscard]] static std::string EntryDetails(const FileEntry& entry, const std::string& sharePath);
    // "FAT32 (boot)", "ext4 (share)", or the type GUID of any other partition.
    [[nodiscard]] static std::string PartitionType(const GptPartition& partition);
    // The line under the partition bar: "Batocera.img - 7.3 GB - disk GUID 1234... - partition table: primary header" (or "backup header
    // (the primary one is damaged)").
    [[nodiscard]] static std::string ImageInfo(const std::string& fileName, std::uint64_t imageSize, const Guid& diskGuid, bool usedBackupHeader);
};

} // namespace RetroManager
