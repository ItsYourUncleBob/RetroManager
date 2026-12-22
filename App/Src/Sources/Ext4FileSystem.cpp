#include "Sources/Ext4FileSystem.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <format>
#include <limits>
#include <optional>

#include "Sources/CheckedMath.h"
#include "Sources/Ext4PathResolver.h"
#include "Sources/Ext4Structs.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

constexpr std::uint32_t MaxLogBlockSize = 6; // 64 KB
constexpr std::uint64_t MaxGroupTableBytes = 256ull * 1024 * 1024;
constexpr std::size_t MaxRuns = 1u << 22;
constexpr std::uint64_t MaxDirectoryBlocks = 1u << 24;
constexpr std::uint64_t MaxLinkTargetBytes = 4096;
constexpr int MaxExtentDepth = 5;
constexpr std::uint32_t UnsupportedIncompat = Ext4::IncompatCompression | Ext4::IncompatJournalDev | Ext4::IncompatMetaBg | Ext4::IncompatEncrypt;

template <class T>
T CopyOut(std::span<const std::byte> bytes, std::size_t offset = 0)
{
    T value{};
    std::memcpy(&value, bytes.data() + offset, std::min(sizeof(T), bytes.size() - offset));
    return value;
}

} // namespace

std::expected<std::unique_ptr<Ext4FileSystem>, Error> Ext4FileSystem::Open(const ImageRegion& region, std::string mountPoint)
{
    std::unique_ptr<Ext4FileSystem> fs(new Ext4FileSystem());
    fs->m_region = region;
    fs->m_mountPoint = std::move(mountPoint);
    while (fs->m_mountPoint.size() > 1 && fs->m_mountPoint.back() == '/')
        fs->m_mountPoint.pop_back();
    if (fs->m_mountPoint == "/")
        fs->m_mountPoint.clear();

    std::array<std::byte, sizeof(Ext4SuperBlock)> raw{};
    if (std::expected<void, Error> read = region.Read(Ext4::SuperBlockOffset, raw, "ext4 superblock"); !read)
        return std::unexpected(read.error());
    const Ext4SuperBlock sb = CopyOut<Ext4SuperBlock>(raw);
    if (sb.s_magic != Ext4::SuperMagic)
        return std::unexpected(Error(std::format("ext4 superblock: bad magic number 0x{:04X} (expected 0xEF53); this is not an ext4 partition", sb.s_magic)));

    Ext4Geometry& geo = fs->m_geometry;
    if (sb.s_log_block_size > MaxLogBlockSize)
        return std::unexpected(Error(std::format("ext4 superblock: invalid block size exponent {}", sb.s_log_block_size)));
    geo.blockSize = 1024u << sb.s_log_block_size;

    const bool dynamic = sb.s_rev_level >= 1;
    const std::uint32_t incompat = dynamic ? sb.s_feature_incompat : 0;
    if ((incompat & UnsupportedIncompat) != 0)
    {
        return std::unexpected(Error(std::format("ext4 superblock: unsupported incompatible features 0x{:X} (compression, meta_bg, journal device and encryption are not supported)",
                                                 incompat & UnsupportedIncompat)));
    }
    geo.is64Bit = (incompat & Ext4::Incompat64Bit) != 0;
    geo.hasFileType = (incompat & Ext4::IncompatFileType) != 0;
    geo.inodeSize = dynamic ? sb.s_inode_size : 128;
    if (geo.inodeSize < 128 || geo.inodeSize > geo.blockSize || !std::has_single_bit(geo.inodeSize))
        return std::unexpected(Error(std::format("ext4 superblock: invalid inode size {}", geo.inodeSize)));

    geo.blocksPerGroup = sb.s_blocks_per_group;
    geo.inodesPerGroup = sb.s_inodes_per_group;
    geo.inodeCount = sb.s_inodes_count;
    geo.firstDataBlock = sb.s_first_data_block;
    if (geo.blocksPerGroup == 0 || geo.blocksPerGroup > geo.blockSize * 8)
        return std::unexpected(Error(std::format("ext4 superblock: invalid blocks per group {}", geo.blocksPerGroup)));
    if (geo.inodesPerGroup == 0 || geo.inodesPerGroup > geo.blockSize * 8)
        return std::unexpected(Error(std::format("ext4 superblock: invalid inodes per group {}", geo.inodesPerGroup)));

    geo.blockCount = sb.s_blocks_count_lo;
    geo.freeBlockCount = sb.s_free_blocks_count_lo;
    if (geo.is64Bit)
    {
        geo.blockCount |= static_cast<std::uint64_t>(sb.s_blocks_count_hi) << 32;
        geo.freeBlockCount |= static_cast<std::uint64_t>(sb.s_free_blocks_count_hi) << 32;
    }
    if (geo.blockCount == 0 || geo.firstDataBlock >= geo.blockCount)
        return std::unexpected(Error(std::format("ext4 superblock: invalid block count {} (first data block {})", geo.blockCount, geo.firstDataBlock)));
    const std::optional<std::uint64_t> fsBytes = CheckedMath::Multiply(geo.blockCount, geo.blockSize);
    if (!fsBytes || *fsBytes > region.Length())
    {
        return std::unexpected(Error(std::format("ext4 superblock: the file system has {} blocks of {} bytes but the partition holds only {} bytes (truncated image?)",
                                                 geo.blockCount, geo.blockSize, region.Length())));
    }

    const std::uint64_t groups = (geo.blockCount - geo.firstDataBlock + geo.blocksPerGroup - 1) / geo.blocksPerGroup;
    if (groups == 0 || groups > std::numeric_limits<std::uint32_t>::max())
        return std::unexpected(Error(std::format("ext4 superblock: invalid group count {}", groups)));
    geo.groupCount = static_cast<std::uint32_t>(groups);
    const std::optional<std::uint64_t> maxInodes = CheckedMath::Multiply(groups, geo.inodesPerGroup);
    if (geo.inodeCount < Ext4::RootInode || !maxInodes || geo.inodeCount > *maxInodes)
        return std::unexpected(Error(std::format("ext4 superblock: invalid inode count {} ({} groups of {})", geo.inodeCount, groups, geo.inodesPerGroup)));

    geo.groupDescSize = 32;
    if (geo.is64Bit)
    {
        geo.groupDescSize = sb.s_desc_size;
        if (geo.groupDescSize < 64 || geo.groupDescSize > 1024 || !std::has_single_bit(geo.groupDescSize))
            return std::unexpected(Error(std::format("ext4 superblock: invalid group descriptor size {} for the 64bit feature", sb.s_desc_size)));
    }

    const char* nameEnd = static_cast<const char*>(std::memchr(sb.s_volume_name, 0, sizeof(sb.s_volume_name)));
    geo.volumeName.assign(sb.s_volume_name, nameEnd != nullptr ? nameEnd : sb.s_volume_name + sizeof(sb.s_volume_name));

    // The group descriptor table follows the superblock's block (see Ext4Geometry::GroupDescriptorTableBlock).
    const std::uint64_t tableBytes = groups * geo.groupDescSize;
    if (tableBytes > MaxGroupTableBytes)
        return std::unexpected(Error(std::format("ext4 group descriptor table: {} groups are too many", groups)));
    std::expected<std::vector<std::byte>, Error> table = region.Read(geo.GroupDescriptorTableOffset(), tableBytes, "ext4 group descriptor table");
    if (!table)
        return std::unexpected(table.error());
    fs->m_inodeTables.resize(static_cast<std::size_t>(groups));
    for (std::size_t group = 0; group < fs->m_inodeTables.size(); ++group)
    {
        const Ext4GroupDesc desc = CopyOut<Ext4GroupDesc>(*table, group * geo.groupDescSize);
        std::uint64_t inodeTable = desc.bg_inode_table_lo;
        if (geo.is64Bit)
            inodeTable |= static_cast<std::uint64_t>(desc.bg_inode_table_hi) << 32;
        fs->m_inodeTables[group] = inodeTable;
    }
    return fs;
}

std::expected<std::vector<std::byte>, Error> Ext4FileSystem::ReadBlock(std::uint64_t block, std::string_view what) const
{
    if (block >= m_geometry.blockCount)
        return std::unexpected(Error(std::format("{}: block {} is outside the file system ({} blocks)", what, block, m_geometry.blockCount)));
    return m_region.Read(block * m_geometry.blockSize, m_geometry.blockSize, what);
}

std::expected<Ext4InodeInfo, Error> Ext4FileSystem::ReadInode(std::uint32_t number) const
{
    if (number == 0 || number > m_geometry.inodeCount)
        return std::unexpected(Error(std::format("inode {} is outside the file system (1 to {})", number, m_geometry.inodeCount)));
    const std::uint32_t group = (number - 1) / m_geometry.inodesPerGroup;
    const std::uint32_t index = (number - 1) % m_geometry.inodesPerGroup;
    if (group >= m_inodeTables.size())
        return std::unexpected(Error(std::format("inode {} belongs to group {} which does not exist", number, group)));
    const std::uint64_t tableBlock = m_inodeTables[group];
    if (tableBlock == 0 || tableBlock >= m_geometry.blockCount)
        return std::unexpected(Error(std::format("inode {}: the inode table of group {} is at invalid block {}", number, group, tableBlock)));

    const std::optional<std::uint64_t> tableOffset = CheckedMath::Multiply(tableBlock, m_geometry.blockSize);
    const std::uint64_t indexOffset = static_cast<std::uint64_t>(index) * m_geometry.inodeSize;
    const std::optional<std::uint64_t> offset = tableOffset ? CheckedMath::Add(*tableOffset, indexOffset) : std::nullopt;
    if (!offset)
        return std::unexpected(Error(std::format("inode {}: position overflows", number)));

    std::array<std::byte, sizeof(Ext4Inode)> raw{};
    const std::size_t count = std::min<std::size_t>(m_geometry.inodeSize, raw.size());
    if (std::expected<void, Error> read = m_region.Read(*offset, std::span<std::byte>(raw.data(), count), std::format("inode {}", number)); !read)
        return std::unexpected(read.error());
    const Ext4Inode inode = CopyOut<Ext4Inode>(raw);
    if (inode.i_mode == 0)
        return std::unexpected(Error(std::format("inode {} is not in use (mode 0) but a directory entry refers to it", number)));

    Ext4InodeInfo info;
    info.number = number;
    info.mode = inode.i_mode;
    info.flags = inode.i_flags;
    info.size = inode.i_size_lo;
    // i_size_high is the upper half of the size of regular files only (for a directory it was once the ACL).
    if (info.IsRegularFile())
        info.size |= static_cast<std::uint64_t>(inode.i_size_high) << 32;
    info.modifiedTime = inode.i_mtime;
    info.linkCount = inode.i_links_count;
    std::memcpy(info.block.data(), inode.i_block, info.block.size());
    return info;
}

std::expected<void, Error> Ext4FileSystem::ReadExtentNode(std::span<const std::byte> node, int expectedDepth, std::uint32_t inode,
                                                          std::vector<Ext4ExtentMap::Run>& runs) const
{
    if (node.size() < sizeof(Ext4ExtentHeader))
        return std::unexpected(Error(std::format("inode {}: extent node is too small", inode)));
    const Ext4ExtentHeader header = CopyOut<Ext4ExtentHeader>(node);
    if (header.eh_magic != Ext4::ExtentMagic)
        return std::unexpected(Error(std::format("inode {}: bad extent tree magic 0x{:04X}", inode, header.eh_magic)));
    if (header.eh_depth > MaxExtentDepth || (expectedDepth >= 0 && header.eh_depth != expectedDepth))
        return std::unexpected(Error(std::format("inode {}: extent tree depth {} is not valid here", inode, header.eh_depth)));
    if (sizeof(Ext4ExtentHeader) + static_cast<std::size_t>(header.eh_entries) * sizeof(Ext4Extent) > node.size())
        return std::unexpected(Error(std::format("inode {}: extent node claims {} entries which do not fit in it", inode, header.eh_entries)));

    for (std::uint16_t i = 0; i < header.eh_entries; ++i)
    {
        const std::size_t entryOffset = sizeof(Ext4ExtentHeader) + static_cast<std::size_t>(i) * sizeof(Ext4Extent);
        if (header.eh_depth == 0)
        {
            const Ext4Extent extent = CopyOut<Ext4Extent>(node, entryOffset);
            if (extent.ee_len == 0)
                return std::unexpected(Error(std::format("inode {}: extent {} has length 0", inode, i)));
            Ext4ExtentMap::Run run;
            run.initialized = extent.ee_len <= 32768;
            run.blockCount = run.initialized ? extent.ee_len : extent.ee_len - 32768u;
            run.logicalBlock = extent.ee_block;
            run.physicalBlock = extent.ee_start_lo | (static_cast<std::uint64_t>(extent.ee_start_hi) << 32);
            const std::optional<std::uint64_t> physicalEnd = CheckedMath::Add(run.physicalBlock, run.blockCount);
            if (!physicalEnd || *physicalEnd > m_geometry.blockCount)
            {
                return std::unexpected(Error(std::format("inode {}: extent {} (blocks {} to {}) is outside the file system ({} blocks)", inode, i,
                                                         run.physicalBlock, run.physicalBlock + run.blockCount, m_geometry.blockCount)));
            }
            if (runs.size() >= MaxRuns)
                return std::unexpected(Error(std::format("inode {}: too many extents", inode)));
            runs.push_back(run);
        }
        else
        {
            const Ext4ExtentIdx index = CopyOut<Ext4ExtentIdx>(node, entryOffset);
            const std::uint64_t child = index.ei_leaf_lo | (static_cast<std::uint64_t>(index.ei_leaf_hi) << 32);
            std::expected<std::vector<std::byte>, Error> block = ReadBlock(child, std::format("inode {}: extent tree node", inode));
            if (!block)
                return std::unexpected(block.error());
            if (std::expected<void, Error> sub = ReadExtentNode(*block, header.eh_depth - 1, inode, runs); !sub)
                return sub;
        }
    }
    return {};
}

std::expected<Ext4ExtentMap, Error> Ext4FileSystem::MapFile(const Ext4InodeInfo& file) const
{
    Ext4ExtentMap map;
    map.size = file.size;
    map.blockSize = m_geometry.blockSize;
    if (file.HasInlineData())
    {
        if (file.size > file.block.size())
        {
            return std::unexpected(Error(std::format("inode {}: inline data of {} bytes continues in extended attributes, which is not supported", file.number, file.size)));
        }
        map.isInline = true;
        map.inlineBytes.assign(file.block.begin(), file.block.begin() + static_cast<std::ptrdiff_t>(file.size));
        return map;
    }
    if (!file.UsesExtents())
    {
        if (file.size == 0)
            return map;
        return std::unexpected(Error(std::format("inode {} uses an old block map (no extents flag, ext2/ext3 style), which is not supported; only extent-mapped files can be read", file.number)));
    }
    if (std::expected<void, Error> nodes = ReadExtentNode(file.block, -1, file.number, map.runs); !nodes)
        return std::unexpected(nodes.error());

    std::ranges::sort(map.runs, {}, &Ext4ExtentMap::Run::logicalBlock);
    for (std::size_t i = 1; i < map.runs.size(); ++i)
    {
        if (map.runs[i - 1].logicalBlock + map.runs[i - 1].blockCount > map.runs[i].logicalBlock)
            return std::unexpected(Error(std::format("inode {}: extents overlap at logical block {}", file.number, map.runs[i].logicalBlock)));
    }
    return map;
}

std::expected<std::size_t, Error> Ext4FileSystem::ReadFileBytes(const Ext4ExtentMap& map, std::uint64_t offset, std::span<std::byte> out) const
{
    if (offset >= map.size || out.empty())
        return std::size_t{0};
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), map.size - offset));
    if (map.isInline)
    {
        std::memcpy(out.data(), map.inlineBytes.data() + offset, count);
        return count;
    }
    std::memset(out.data(), 0, count);

    const std::uint64_t blockSize = map.blockSize;
    const std::uint64_t requestEnd = offset + count;
    // The first run that does not end before the request starts.
    auto run = std::ranges::lower_bound(map.runs, offset / blockSize, {}, [](const Ext4ExtentMap::Run& r) { return r.logicalBlock + r.blockCount; });
    for (; run != map.runs.end(); ++run)
    {
        const std::uint64_t runStart = run->logicalBlock * blockSize;
        const std::uint64_t runEnd = runStart + run->blockCount * blockSize;
        if (runStart >= requestEnd)
            break;
        if (!run->initialized || runEnd <= offset)
            continue;
        const std::uint64_t from = std::max(runStart, offset);
        const std::uint64_t to = std::min(runEnd, requestEnd);
        const std::optional<std::uint64_t> source = CheckedMath::Multiply(run->physicalBlock, blockSize);
        if (!source)
            return std::unexpected(Error("file data position overflows"));
        const std::span<std::byte> target = out.subspan(static_cast<std::size_t>(from - offset), static_cast<std::size_t>(to - from));
        if (std::expected<void, Error> read = m_region.Read(*source + (from - runStart), target, "file data"); !read)
            return std::unexpected(read.error());
    }
    return count;
}

std::expected<void, Error> Ext4FileSystem::ParseDirectoryBlock(std::span<const std::byte> block, std::uint64_t blockNumber, std::vector<Ext4DirEntry>& entries) const
{
    std::size_t position = 0;
    while (position < block.size())
    {
        if (position + sizeof(Ext4DirEntryHeader) > block.size())
            return std::unexpected(Error(std::format("directory block {}: entry at offset {} runs past the block", blockNumber, position)));
        const Ext4DirEntryHeader header = CopyOut<Ext4DirEntryHeader>(block, position);
        if (header.rec_len < sizeof(Ext4DirEntryHeader) || header.rec_len % 4 != 0 || position + header.rec_len > block.size())
        {
            return std::unexpected(Error(std::format("directory block {}: entry at offset {} has an invalid record length {}", blockNumber, position, header.rec_len)));
        }
        if (header.inode != 0)
        {
            const std::size_t nameLength = m_geometry.hasFileType ? header.name_len : (header.name_len | (static_cast<std::size_t>(header.file_type) << 8));
            if (nameLength == 0 || sizeof(Ext4DirEntryHeader) + nameLength > header.rec_len)
                return std::unexpected(Error(std::format("directory block {}: entry at offset {} has an invalid name length {}", blockNumber, position, nameLength)));
            if (header.inode > m_geometry.inodeCount)
                return std::unexpected(Error(std::format("directory block {}: entry at offset {} refers to inode {} which does not exist", blockNumber, position, header.inode)));
            Ext4DirEntry entry;
            entry.name.assign(reinterpret_cast<const char*>(block.data() + position + sizeof(Ext4DirEntryHeader)), nameLength);
            if (entry.name.find_first_of(std::string_view("/\0", 2)) != std::string::npos)
                return std::unexpected(Error(std::format("directory block {}: entry at offset {} has '/' or NUL in its name", blockNumber, position)));
            entry.inode = header.inode;
            entry.fileType = m_geometry.hasFileType ? header.file_type : Ext4::FtUnknown;
            entries.push_back(std::move(entry));
        }
        position += header.rec_len;
    }
    return {};
}

std::expected<std::vector<Ext4DirEntry>, Error> Ext4FileSystem::ReadDirectory(const Ext4InodeInfo& directory) const
{
    if (!directory.IsDirectory())
        return std::unexpected(Error(std::format("inode {} is not a directory", directory.number)));
    if (directory.HasInlineData())
        return std::unexpected(Error(std::format("inode {}: inline directories are not supported", directory.number)));
    if (directory.size / m_geometry.blockSize > MaxDirectoryBlocks)
        return std::unexpected(Error(std::format("inode {}: directory size {} is not plausible", directory.number, directory.size)));

    std::expected<Ext4ExtentMap, Error> map = MapFile(directory);
    if (!map)
        return std::unexpected(map.error());
    const std::uint64_t blockCount = (directory.size + m_geometry.blockSize - 1) / m_geometry.blockSize;
    std::vector<Ext4DirEntry> entries;
    for (const Ext4ExtentMap::Run& run : map->runs)
    {
        if (!run.initialized)
            continue;
        for (std::uint64_t i = 0; i < run.blockCount && run.logicalBlock + i < blockCount; ++i)
        {
            std::expected<std::vector<std::byte>, Error> block = ReadBlock(run.physicalBlock + i, std::format("directory inode {}", directory.number));
            if (!block)
                return std::unexpected(block.error());
            if (std::expected<void, Error> parsed = ParseDirectoryBlock(*block, run.physicalBlock + i, entries); !parsed)
                return std::unexpected(parsed.error().WithContext(std::format("directory inode {}", directory.number)));
        }
    }
    return entries;
}

std::expected<std::string, Error> Ext4FileSystem::ReadLinkTarget(const Ext4InodeInfo& link) const
{
    if (!link.IsSymlink())
        return std::unexpected(Error(std::format("inode {} is not a symbolic link", link.number)));
    if (link.size == 0 || link.size > MaxLinkTargetBytes)
        return std::unexpected(Error(std::format("inode {}: symbolic link text of {} bytes is not valid", link.number, link.size)));

    std::string text(static_cast<std::size_t>(link.size), '\0');
    if (!link.UsesExtents() && link.size <= Ext4::FastSymlinkMax)
    {
        // A fast symbolic link: the text is in i_block (also inline data of at most 60 bytes).
        std::memcpy(text.data(), link.block.data(), text.size());
    }
    else
    {
        std::expected<Ext4ExtentMap, Error> map = MapFile(link);
        if (!map)
            return std::unexpected(map.error());
        std::expected<std::size_t, Error> read = ReadFileBytes(*map, 0, std::as_writable_bytes(std::span<char>(text)));
        if (!read)
            return std::unexpected(read.error());
        if (*read != text.size())
            return std::unexpected(Error(std::format("inode {}: symbolic link text is shorter than its size", link.number)));
    }
    if (text.find('\0') != std::string::npos)
        return std::unexpected(Error(std::format("inode {}: symbolic link text contains a NUL byte", link.number)));
    return text;
}

std::expected<Ext4PathResult, Error> Ext4FileSystem::ResolvePath(std::string_view path, bool followFinalLink) const
{
    return Ext4PathResolver::Resolve(*this, path, followFinalLink);
}

} // namespace RetroManager
