#include "Browser/BrowserFormat.h"

#include <chrono>
#include <format>

namespace RetroManager
{

std::string BrowserFormat::Size(std::uint64_t bytes)
{
    if (bytes < 1024)
        return std::format("{} B", bytes);
    static constexpr const char* Units[] = {"KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = -1;
    do
    {
        value /= 1024.0;
        ++unit;
    } while (value >= 1024.0 && unit < 3);
    return std::format("{:.1f} {}", value, Units[unit]);
}

std::string BrowserFormat::Time(std::int64_t secondsSince1970)
{
    if (secondsSince1970 <= 0)
        return {};
    const std::chrono::sys_seconds time{std::chrono::seconds(secondsSince1970)};
    return std::format("{:%Y-%m-%d %H:%M}", time);
}

std::string BrowserFormat::EntryDetails(const FileEntry& entry, const std::string& sharePath)
{
    std::string text = std::format("Name: {}\nPath: {}\n", entry.name.empty() ? "/" : entry.name, sharePath);
    switch (entry.kind)
    {
    case FileKind::File: text += std::format("Kind: file\nSize: {} ({} bytes)\n", Size(entry.size), entry.size); break;
    case FileKind::Directory: text += "Kind: folder\n"; break;
    case FileKind::Other: text += "Kind: special file\n"; break;
    case FileKind::Missing: text += "Kind: nothing (the link leads nowhere)\n"; break;
    }
    if (entry.modifiedTime > 0)
        text += "Modified: " + Time(entry.modifiedTime) + " UTC\n";
    if (entry.isSymlink)
    {
        text += "Link to: " + (entry.linkTarget.empty() ? std::string("(unknown)") : entry.linkTarget) + "\n";
        switch (entry.linkState)
        {
        case LinkState::Resolved: text += "Link state: followed\n"; break;
        case LinkState::Broken: text += "Link state: broken (the target does not exist)\n"; break;
        case LinkState::Loop: text += "Link state: loop\n"; break;
        case LinkState::TooDeep: text += "Link state: too many links in a row\n"; break;
        case LinkState::None: break;
        }
    }
    if (!text.empty() && text.back() == '\n')
        text.pop_back();
    return text;
}

std::string BrowserFormat::PartitionType(const GptPartition& partition)
{
    if (partition.IsBootPartition())
        return "FAT32 (boot)";
    if (partition.IsSharePartition())
        return "ext4 (share)";
    return partition.typeGuid.ToString();
}

std::string BrowserFormat::ImageInfo(const std::string& fileName, std::uint64_t imageSize, const Guid& diskGuid, bool usedBackupHeader)
{
    return std::format("{} - {} - disk GUID {} - partition table: {}", fileName, Size(imageSize), diskGuid.ToString(),
                       usedBackupHeader ? "backup header (the primary one is damaged)" : "primary header");
}

} // namespace RetroManager
