#include "Sources/DiskImage.h"

#include <algorithm>
#include <format>

#include "Path.h"
#include "Sources/CheckedMath.h"
#include "Sources/Ext4ContentSource.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

LinkState LinkStateOf(Ext4PathStatus status, bool isSymlink)
{
    switch (status)
    {
    case Ext4PathStatus::Found:
        return isSymlink ? LinkState::Resolved : LinkState::None;
    case Ext4PathStatus::LinkLoop:
        return LinkState::Loop;
    case Ext4PathStatus::LinkTooDeep:
        return LinkState::TooDeep;
    case Ext4PathStatus::BrokenLink:
        return LinkState::Broken;
    default:
        return LinkState::None;
    }
}

} // namespace

std::expected<std::unique_ptr<DiskImage>, Error> DiskImage::Open(const std::filesystem::path& imagePath)
{
    std::unique_ptr<DiskImage> image(new DiskImage());
    std::expected<std::unique_ptr<ImageFile>, Error> file = ImageFile::Open(imagePath);
    if (!file)
        return std::unexpected(file.error());
    image->m_file = std::move(*file);

    std::expected<GptTable, Error> gpt = GptTable::Read(*image->m_file);
    if (!gpt)
        return std::unexpected(gpt.error().WithContext(std::format("'{}'", GenericData::Path::ToNativeUtf8(imagePath))));
    image->m_gpt = std::move(*gpt);

    const GptPartition* share = image->m_gpt.SharePartition();
    if (share == nullptr)
        return std::unexpected(Error(std::format("'{}' has no Linux file system (SHARE) partition", GenericData::Path::ToNativeUtf8(imagePath))));
    std::expected<ImageRegion, Error> region = image->PartitionRegion(*share);
    if (!region)
        return std::unexpected(region.error());
    std::expected<std::unique_ptr<Ext4FileSystem>, Error> fs = Ext4FileSystem::Open(*region, ShareMountPoint);
    if (!fs)
        return std::unexpected(fs.error().WithContext(std::format("SHARE partition of '{}'", GenericData::Path::ToNativeUtf8(imagePath))));
    image->m_share = std::move(*fs);
    return image;
}

std::expected<ImageRegion, Error> DiskImage::PartitionRegion(const GptPartition& partition) const
{
    const std::optional<std::uint64_t> offset = CheckedMath::Multiply(partition.startLba, GptPartition::SectorSize);
    const std::optional<std::uint64_t> length = CheckedMath::Multiply(partition.endLba - partition.startLba + 1, GptPartition::SectorSize);
    const std::optional<std::uint64_t> end = offset && length ? CheckedMath::Add(*offset, *length) : std::nullopt;
    if (!end || *end > m_file->Size())
    {
        return std::unexpected(Error(std::format("partition {} ('{}', sectors {} to {}) extends beyond the end of the image ({} bytes): the image is truncated", partition.slot,
                                                 partition.name, partition.startLba, partition.endLba, m_file->Size())));
    }
    return ImageRegion(*m_file, *offset, *length);
}

std::string DiskImage::Describe() const
{
    return "disk image " + GenericData::Path::ToNativeUtf8(m_file->Path());
}

FileEntry DiskImage::MakeEntry(std::string name, const Ext4PathResult& result) const
{
    FileEntry entry;
    entry.name = std::move(name);
    entry.isSymlink = result.finalIsSymlink;
    entry.linkTarget = result.linkTarget;
    entry.linkState = LinkStateOf(result.status, result.finalIsSymlink);
    if (result.status == Ext4PathStatus::Found)
    {
        const Ext4InodeInfo& inode = result.inode;
        entry.kind = inode.IsDirectory() ? FileKind::Directory : inode.IsRegularFile() ? FileKind::File : FileKind::Other;
        entry.size = inode.IsRegularFile() ? inode.size : 0;
        entry.modifiedTime = inode.modifiedTime;
    }
    return entry;
}

std::expected<FileEntry, Error> DiskImage::Stat(std::string_view sharePath) const
{
    std::expected<Ext4PathResult, Error> result = m_share->ResolvePath(sharePath, true);
    if (!result)
        return std::unexpected(result.error());
    return MakeEntry(SharePath::FileName(sharePath), *result);
}

std::expected<std::vector<FileEntry>, Error> DiskImage::ListDirectory(std::string_view sharePath) const
{
    std::expected<Ext4PathResult, Error> directory = m_share->ResolvePath(sharePath, true);
    if (!directory)
        return std::unexpected(directory.error());
    if (directory->status != Ext4PathStatus::Found)
        return std::unexpected(Error(std::format("'{}' does not exist in the image", sharePath)));
    if (!directory->inode.IsDirectory())
        return std::unexpected(Error(std::format("'{}' is not a directory", sharePath)));

    std::expected<std::vector<Ext4DirEntry>, Error> raw = m_share->ReadDirectory(directory->inode);
    if (!raw)
        return std::unexpected(raw.error().WithContext(std::format("listing '{}'", sharePath)));

    std::vector<FileEntry> entries;
    entries.reserve(raw->size());
    for (const Ext4DirEntry& item : *raw)
    {
        if (item.name == "." || item.name == "..")
            continue;
        std::expected<Ext4InodeInfo, Error> inode = m_share->ReadInode(item.inode);
        if (!inode)
            return std::unexpected(inode.error().WithContext(std::format("listing '{}', entry '{}'", sharePath, item.name)));
        if (inode->IsSymlink())
        {
            // Resolved by path from the directory's own resolved location, so relative links start in the right place.
            std::expected<Ext4PathResult, Error> resolved = m_share->ResolvePath(SharePath::Join(directory->resolvedPath, item.name), true);
            if (!resolved)
                return std::unexpected(resolved.error());
            entries.push_back(MakeEntry(item.name, *resolved));
        }
        else
        {
            Ext4PathResult plain;
            plain.status = Ext4PathStatus::Found;
            plain.inode = *inode;
            entries.push_back(MakeEntry(item.name, plain));
        }
    }
    std::ranges::sort(entries, {}, &FileEntry::name);
    return entries;
}

std::expected<std::unique_ptr<GenericData::IReadSource>, Error> DiskImage::OpenFile(std::string_view sharePath) const
{
    std::expected<Ext4PathResult, Error> result = m_share->ResolvePath(sharePath, true);
    if (!result)
        return std::unexpected(result.error());
    if (result->status != Ext4PathStatus::Found)
        return std::unexpected(Error(std::format("'{}' cannot be opened: it does not exist in the image or is a symbolic link that does not resolve", sharePath)));
    if (!result->inode.IsRegularFile())
        return std::unexpected(Error(std::format("'{}' is not a regular file", sharePath)));
    std::expected<std::unique_ptr<Ext4ContentSource>, Error> source = Ext4ContentSource::Open(*m_share, result->inode);
    if (!source)
        return std::unexpected(source.error().WithContext(std::format("opening '{}'", sharePath)));
    return std::unique_ptr<GenericData::IReadSource>(std::move(*source));
}

} // namespace RetroManager
