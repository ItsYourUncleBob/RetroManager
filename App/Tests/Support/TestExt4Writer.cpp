#include "Support/TestExt4Writer.h"

#include <algorithm>
#include <stdexcept>

#include "Sources/SharePath.h"
#include "Support/TestBytes.h"

namespace RetroManagerTests
{

namespace
{

// Byte offsets of the fields written, from the kernel documentation (ext4.docs.kernel.org, "Layout" and "Data Structures").
// Superblock (at byte 1024 of the partition):
constexpr std::size_t SbInodesCount = 0x00;
constexpr std::size_t SbBlocksCountLo = 0x04;
constexpr std::size_t SbFreeBlocksCountLo = 0x0C;
constexpr std::size_t SbFreeInodesCount = 0x10;
constexpr std::size_t SbFirstDataBlock = 0x14;
constexpr std::size_t SbLogBlockSize = 0x18;
constexpr std::size_t SbLogClusterSize = 0x1C;
constexpr std::size_t SbBlocksPerGroup = 0x20;
constexpr std::size_t SbClustersPerGroup = 0x24;
constexpr std::size_t SbInodesPerGroup = 0x28;
constexpr std::size_t SbMagic = 0x38; // 0xEF53
constexpr std::size_t SbState = 0x3A;
constexpr std::size_t SbErrors = 0x3C;
constexpr std::size_t SbRevLevel = 0x4C;
constexpr std::size_t SbFirstIno = 0x54;
constexpr std::size_t SbInodeSize = 0x58;
constexpr std::size_t SbFeatureCompat = 0x5C;
constexpr std::size_t SbFeatureIncompat = 0x60;
constexpr std::size_t SbFeatureRoCompat = 0x64;
constexpr std::size_t SbVolumeName = 0x78;
constexpr std::size_t SbDescSize = 0xFE;
constexpr std::size_t SbBlocksCountHi = 0x150;
constexpr std::size_t SbFreeBlocksCountHi = 0x158;
constexpr std::size_t SbMinExtraIsize = 0x15C;
constexpr std::size_t SbWantExtraIsize = 0x15E;
// Group descriptor:
constexpr std::size_t GdBlockBitmapLo = 0x00;
constexpr std::size_t GdInodeBitmapLo = 0x04;
constexpr std::size_t GdInodeTableLo = 0x08;
constexpr std::size_t GdFreeBlocksCountLo = 0x0C;
constexpr std::size_t GdFreeInodesCountLo = 0x0E;
constexpr std::size_t GdUsedDirsCountLo = 0x10;
constexpr std::size_t GdBlockBitmapHi = 0x20;
constexpr std::size_t GdInodeBitmapHi = 0x24;
constexpr std::size_t GdInodeTableHi = 0x28;
// Inode:
constexpr std::size_t InMode = 0x00;
constexpr std::size_t InSizeLo = 0x04;
constexpr std::size_t InAtime = 0x08;
constexpr std::size_t InCtime = 0x0C;
constexpr std::size_t InMtime = 0x10;
constexpr std::size_t InLinksCount = 0x1A;
constexpr std::size_t InBlocksLo = 0x1C; // in 512-byte units
constexpr std::size_t InFlags = 0x20;
constexpr std::size_t InBlock = 0x28; // 60 bytes
constexpr std::size_t InSizeHigh = 0x6C;
constexpr std::size_t InExtraIsize = 0x80;
// Extent tree: header (12 bytes) then 12-byte entries.
constexpr std::size_t ExHeaderEntries = 2;
constexpr std::size_t ExHeaderMax = 4;
constexpr std::size_t ExHeaderDepth = 6;
constexpr std::size_t ExLeafBlock = 0;
constexpr std::size_t ExLeafLen = 4;
constexpr std::size_t ExLeafStartHi = 6;
constexpr std::size_t ExLeafStartLo = 8;
constexpr std::size_t ExIndexBlock = 0;
constexpr std::size_t ExIndexLeafLo = 4;
constexpr std::size_t ExIndexLeafHi = 8;
// Directory entry: inode(4) rec_len(2) name_len(1) file_type(1) name.
constexpr std::size_t DeInode = 0;
constexpr std::size_t DeRecLen = 4;
constexpr std::size_t DeNameLen = 6;
constexpr std::size_t DeFileType = 7;
constexpr std::size_t DeName = 8;

constexpr std::uint32_t FirstFreeInode = 11;
constexpr std::uint32_t FixedTime = 1700000000u;
constexpr std::uint32_t ExtentsFlag = 0x80000;

struct Extent
{
    std::uint64_t logical = 0;
    std::uint64_t physical = 0;
    std::uint64_t count = 0;
};

// Lays the blocks of the file system out and hands them to the nodes.
class ImageBuilder
{
public:
    explicit ImageBuilder(const TestExt4Options& options)
    {
        blockSize = options.blockSize;
        blocks = options.totalBytes / blockSize;
        firstData = blockSize == 1024 ? 1 : 0;
        blocksPerGroup = options.blocksPerGroup != 0 ? options.blocksPerGroup : (1024 * 1024) / blockSize;
        inodesPerGroup = options.inodesPerGroup;
        inodeSize = options.inodeSize;
        descSize = options.is64Bit ? 64 : 32;
        groups = static_cast<std::uint32_t>((blocks - firstData + blocksPerGroup - 1) / blocksPerGroup);
        inodeTableBlocks = inodesPerGroup * inodeSize / blockSize;
        gdtBlocks = (static_cast<std::uint64_t>(groups) * descSize + blockSize - 1) / blockSize;
        used.assign(static_cast<std::size_t>(blocks), false);
        // The metadata of every group is in use: [superblock + descriptor table in group 0] bitmaps and inode table.
        for (std::uint32_t g = 0; g < groups; ++g)
        {
            for (std::uint64_t b = GroupStart(g); b < DataStart(g); ++b)
                used[static_cast<std::size_t>(b)] = true;
        }
        // For 1 KB blocks block 0 (the boot block) belongs to no group but is not free either.
        if (firstData == 1)
            used[0] = true;
        cursorGroup = 0;
        cursor = DataStart(0);
    }

    std::uint64_t GroupStart(std::uint32_t g) const { return firstData + static_cast<std::uint64_t>(g) * blocksPerGroup; }
    std::uint64_t GroupEnd(std::uint32_t g) const { return std::min<std::uint64_t>(GroupStart(g) + blocksPerGroup, blocks); }
    std::uint64_t MetadataStart(std::uint32_t g) const { return GroupStart(g) + (g == 0 ? 1 + gdtBlocks : 0); }
    std::uint64_t BlockBitmapBlock(std::uint32_t g) const { return MetadataStart(g); }
    std::uint64_t InodeBitmapBlock(std::uint32_t g) const { return MetadataStart(g) + 1; }
    std::uint64_t InodeTableBlock(std::uint32_t g) const { return MetadataStart(g) + 2; }
    std::uint64_t DataStart(std::uint32_t g) const { return InodeTableBlock(g) + inodeTableBlocks; }

    // Takes up to `most` blocks that are contiguous and inside one group.
    Extent AllocateRun(std::uint64_t most)
    {
        while (cursorGroup < groups && cursor >= GroupEnd(cursorGroup))
        {
            ++cursorGroup;
            if (cursorGroup < groups)
                cursor = DataStart(cursorGroup);
        }
        if (cursorGroup >= groups)
            throw std::logic_error("the test ext4 image is full");
        Extent run;
        run.physical = cursor;
        run.count = std::min(most, GroupEnd(cursorGroup) - cursor);
        for (std::uint64_t b = cursor; b < cursor + run.count; ++b)
            used[static_cast<std::size_t>(b)] = true;
        cursor += run.count;
        return run;
    }

    std::vector<Extent> Allocate(std::uint64_t count, const TestExt4FileLayout& layout)
    {
        std::vector<Extent> extents;
        std::uint64_t logical = 0;
        while (count > 0)
        {
            const std::uint64_t most = layout.maxBlocksPerExtent != 0 ? std::min<std::uint64_t>(count, layout.maxBlocksPerExtent) : count;
            Extent run = AllocateRun(std::min<std::uint64_t>(most, 32768));
            run.logical = logical;
            logical += run.count;
            count -= run.count;
            extents.push_back(run);
            if (layout.gapBetweenExtents)
                ++cursor;
            if (layout.holeBetweenExtents && count > 0)
            {
                const std::uint64_t hole = std::min<std::uint64_t>(count, run.count);
                logical += hole;
                count -= hole;
            }
        }
        return extents;
    }

    std::uint32_t blockSize = 0;
    std::uint64_t blocks = 0;
    std::uint64_t firstData = 0;
    std::uint32_t blocksPerGroup = 0;
    std::uint32_t inodesPerGroup = 0;
    std::uint32_t inodeSize = 0;
    std::uint32_t descSize = 0;
    std::uint32_t groups = 0;
    std::uint64_t inodeTableBlocks = 0;
    std::uint64_t gdtBlocks = 0;
    std::vector<bool> used;
    std::uint32_t cursorGroup = 0;
    std::uint64_t cursor = 0;
};

void WriteExtentHeader(std::span<std::byte> node, std::uint16_t entries, std::uint16_t max, std::uint16_t depth)
{
    TestBytes::Put16(node, 0, 0xF30A);
    TestBytes::Put16(node, ExHeaderEntries, entries);
    TestBytes::Put16(node, ExHeaderMax, max);
    TestBytes::Put16(node, ExHeaderDepth, depth);
}

void WriteLeafEntries(std::span<std::byte> node, const std::vector<Extent>& list)
{
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const std::size_t at = 12 + 12 * i;
        TestBytes::Put32(node, at + ExLeafBlock, static_cast<std::uint32_t>(list[i].logical));
        TestBytes::Put16(node, at + ExLeafLen, static_cast<std::uint16_t>(list[i].count));
        TestBytes::Put16(node, at + ExLeafStartHi, static_cast<std::uint16_t>(list[i].physical >> 32));
        TestBytes::Put32(node, at + ExLeafStartLo, static_cast<std::uint32_t>(list[i].physical));
    }
}

// Writes the extent tree of a file into the 60 bytes of i_block, putting a leaf block in the image when there are more than four
// extents.
void WriteExtentTree(ImageBuilder& layout, std::vector<std::byte>& image, std::span<std::byte> iBlock, const std::vector<Extent>& extents,
                     std::uint64_t& extraBlocks)
{
    if (extents.size() <= 4)
    {
        WriteExtentHeader(iBlock, static_cast<std::uint16_t>(extents.size()), 4, 0);
        WriteLeafEntries(iBlock, extents);
        return;
    }
    const std::uint64_t leafCapacity = (layout.blockSize - 12) / 12;
    if (extents.size() > leafCapacity)
        throw std::logic_error("too many extents for one leaf block in the test writer");
    const Extent leaf = layout.AllocateRun(1);
    ++extraBlocks;
    std::span<std::byte> leafBytes(image.data() + leaf.physical * layout.blockSize, layout.blockSize);
    WriteExtentHeader(leafBytes, static_cast<std::uint16_t>(extents.size()), static_cast<std::uint16_t>(leafCapacity), 0);
    WriteLeafEntries(leafBytes, extents);
    WriteExtentHeader(iBlock, 1, 4, 1);
    TestBytes::Put32(iBlock, 12 + ExIndexBlock, 0);
    TestBytes::Put32(iBlock, 12 + ExIndexLeafLo, static_cast<std::uint32_t>(leaf.physical));
    TestBytes::Put16(iBlock, 12 + ExIndexLeafHi, static_cast<std::uint16_t>(leaf.physical >> 32));
}

} // namespace

std::uint64_t TestExt4Image::InodeOffset(const std::string& path) const
{
    const std::uint32_t number = inodeNumbers.at(path);
    const std::uint32_t group = (number - 1) / inodesPerGroup;
    const std::uint32_t index = (number - 1) % inodesPerGroup;
    return inodeTableBlocks[group] * blockSize + static_cast<std::uint64_t>(index) * inodeSize;
}

TestExt4Writer::TestExt4Writer(TestExt4Options options) : m_options(options)
{
    m_nodes.emplace_back(); // the root directory
}

std::size_t TestExt4Writer::EnsureDirectory(const std::vector<std::string>& parts)
{
    std::size_t current = 0;
    for (const std::string& part : parts)
    {
        std::size_t next = m_nodes.size();
        for (const std::size_t child : m_nodes[current].children)
        {
            if (m_nodes[child].name == part)
                next = child;
        }
        if (next == m_nodes.size())
        {
            Node node;
            node.name = part;
            node.kind = Kind::Directory;
            m_nodes.push_back(std::move(node));
            m_nodes[current].children.push_back(next);
        }
        current = next;
    }
    return current;
}

std::size_t TestExt4Writer::AddNode(std::string_view path, Kind kind)
{
    std::vector<std::string> parts = RetroManager::SharePath::Split(path);
    const std::string name = parts.back();
    parts.pop_back();
    const std::size_t parent = EnsureDirectory(parts);
    Node node;
    node.name = name;
    node.kind = kind;
    m_nodes.push_back(std::move(node));
    m_nodes[parent].children.push_back(m_nodes.size() - 1);
    return m_nodes.size() - 1;
}

void TestExt4Writer::AddDirectory(std::string_view path)
{
    EnsureDirectory(RetroManager::SharePath::Split(path));
}

void TestExt4Writer::AddFile(std::string_view path, std::vector<std::byte> bytes, TestExt4FileLayout layout)
{
    const std::size_t index = AddNode(path, Kind::File);
    m_nodes[index].data = std::move(bytes);
    m_nodes[index].layout = layout;
}

void TestExt4Writer::AddSymlink(std::string_view path, std::string_view target)
{
    const std::size_t index = AddNode(path, Kind::Symlink);
    m_nodes[index].target = std::string(target);
}

TestExt4Image TestExt4Writer::Build() const
{
    ImageBuilder layout(m_options);
    const std::uint32_t bs = layout.blockSize;
    TestExt4Image result;
    result.bytes.assign(static_cast<std::size_t>(m_options.totalBytes), std::byte{0});
    result.blockSize = bs;
    result.inodeSize = layout.inodeSize;
    result.inodesPerGroup = layout.inodesPerGroup;
    result.groupCount = layout.groups;
    result.groupDescriptorOffset = (layout.GroupStart(0) + 1) * bs;
    for (std::uint32_t g = 0; g < layout.groups; ++g)
        result.inodeTableBlocks.push_back(layout.InodeTableBlock(g));
    std::vector<std::byte>& image = result.bytes;

    // Inode numbers: the root is 2, everything else follows from 11 in creation order.
    std::vector<std::uint32_t> inodeOf(m_nodes.size());
    std::vector<std::string> pathOf(m_nodes.size());
    inodeOf[0] = 2;
    pathOf[0] = "/";
    for (std::size_t i = 1; i < m_nodes.size(); ++i)
        inodeOf[i] = FirstFreeInode + static_cast<std::uint32_t>(i - 1);
    std::vector<std::size_t> parentOf(m_nodes.size(), 0);
    for (std::size_t i = 0; i < m_nodes.size(); ++i)
    {
        for (const std::size_t child : m_nodes[i].children)
        {
            parentOf[child] = i;
            pathOf[child] = (i == 0 ? std::string() : pathOf[i]) + "/" + m_nodes[child].name;
        }
    }
    for (std::size_t i = 0; i < m_nodes.size(); ++i)
        result.inodeNumbers[pathOf[i]] = inodeOf[i];
    const std::uint32_t inodeCount = layout.groups * layout.inodesPerGroup;
    if (inodeOf.back() > inodeCount)
        throw std::logic_error("too many inodes for the test ext4 image");

    std::vector<std::uint32_t> usedDirsPerGroup(layout.groups, 0);
    for (std::size_t i = 0; i < m_nodes.size(); ++i)
    {
        const Node& node = m_nodes[i];
        const std::uint32_t number = inodeOf[i];
        const std::size_t inodeAt = static_cast<std::size_t>(result.InodeOffset(pathOf[i]));
        std::span<std::byte> inode(image.data() + inodeAt, layout.inodeSize);
        std::span<std::byte> iBlock = inode.subspan(InBlock, 60);

        std::uint16_t mode = 0;
        std::uint32_t flags = ExtentsFlag;
        std::uint64_t size = 0;
        std::uint64_t dataBlocks = 0;
        std::uint64_t extraBlocks = 0;
        std::uint16_t links = 1;

        if (node.kind == Kind::File)
        {
            mode = 0x81A4;
            size = node.data.size();
            dataBlocks = (size + bs - 1) / bs;
            const std::vector<Extent> extents = layout.Allocate(dataBlocks, node.layout);
            for (const Extent& e : extents)
                std::copy(node.data.begin() + static_cast<std::ptrdiff_t>(e.logical * bs),
                          node.data.begin() + static_cast<std::ptrdiff_t>(std::min<std::uint64_t>((e.logical + e.count) * bs, size)),
                          image.begin() + static_cast<std::ptrdiff_t>(e.physical * bs));
            WriteExtentTree(layout, image, iBlock, extents, extraBlocks);
        }
        else if (node.kind == Kind::Symlink)
        {
            mode = 0xA1FF;
            size = node.target.size();
            if (size <= 59)
            {
                // A fast symbolic link: the text is in i_block, there are no blocks and no extents flag.
                flags = 0;
                std::copy_n(reinterpret_cast<const std::byte*>(node.target.data()), node.target.size(), iBlock.begin());
            }
            else
            {
                dataBlocks = 1;
                const std::vector<Extent> extents = layout.Allocate(1, {});
                std::copy_n(reinterpret_cast<const std::byte*>(node.target.data()), node.target.size(),
                            image.begin() + static_cast<std::ptrdiff_t>(extents[0].physical * bs));
                WriteExtentTree(layout, image, iBlock, extents, extraBlocks);
            }
        }
        else
        {
            mode = 0x41ED;
            links = 2;
            usedDirsPerGroup[(number - 1) / layout.inodesPerGroup] += 1;
            // "." and ".." first, then the children, packed into blocks.
            struct Entry
            {
                std::string name;
                std::uint32_t inode;
                std::uint8_t type;
            };
            std::vector<Entry> entries = {{".", number, 2}, {"..", inodeOf[parentOf[i]], 2}};
            for (const std::size_t child : node.children)
            {
                const Node& c = m_nodes[child];
                entries.push_back({c.name, inodeOf[child], static_cast<std::uint8_t>(c.kind == Kind::Directory ? 2 : c.kind == Kind::Symlink ? 7 : 1)});
                if (c.kind == Kind::Directory)
                    ++links;
            }
            std::vector<std::vector<std::byte>> blocks(1, std::vector<std::byte>(bs));
            std::size_t position = 0;
            std::size_t lastAt = 0;
            for (const Entry& e : entries)
            {
                const std::size_t need = DeName + ((e.name.size() + 3) & ~std::size_t{3});
                if (position + need > bs)
                {
                    TestBytes::Put16(blocks.back(), lastAt + DeRecLen, static_cast<std::uint16_t>(bs - lastAt));
                    blocks.emplace_back(bs);
                    position = 0;
                }
                std::span<std::byte> block(blocks.back());
                TestBytes::Put32(block, position + DeInode, e.inode);
                TestBytes::Put16(block, position + DeRecLen, static_cast<std::uint16_t>(need));
                block[position + DeNameLen] = static_cast<std::byte>(e.name.size());
                block[position + DeFileType] = static_cast<std::byte>(e.type);
                std::copy_n(reinterpret_cast<const std::byte*>(e.name.data()), e.name.size(), block.begin() + static_cast<std::ptrdiff_t>(position + DeName));
                lastAt = position;
                position += need;
            }
            TestBytes::Put16(blocks.back(), lastAt + DeRecLen, static_cast<std::uint16_t>(bs - lastAt));
            size = static_cast<std::uint64_t>(blocks.size()) * bs;
            dataBlocks = blocks.size();
            const std::vector<Extent> extents = layout.Allocate(dataBlocks, {});
            for (const Extent& e : extents)
            {
                for (std::uint64_t b = 0; b < e.count; ++b)
                    std::copy(blocks[static_cast<std::size_t>(e.logical + b)].begin(), blocks[static_cast<std::size_t>(e.logical + b)].end(),
                              image.begin() + static_cast<std::ptrdiff_t>((e.physical + b) * bs));
            }
            WriteExtentTree(layout, image, iBlock, extents, extraBlocks);
        }

        TestBytes::Put16(inode, InMode, mode);
        TestBytes::Put32(inode, InSizeLo, static_cast<std::uint32_t>(size));
        if (node.kind == Kind::File)
            TestBytes::Put32(inode, InSizeHigh, static_cast<std::uint32_t>(size >> 32));
        TestBytes::Put32(inode, InAtime, FixedTime);
        TestBytes::Put32(inode, InCtime, FixedTime);
        TestBytes::Put32(inode, InMtime, FixedTime + number);
        TestBytes::Put16(inode, InLinksCount, links);
        TestBytes::Put32(inode, InBlocksLo, static_cast<std::uint32_t>((dataBlocks + extraBlocks) * (bs / 512)));
        TestBytes::Put32(inode, InFlags, flags);
        if (layout.inodeSize > 128)
            TestBytes::Put16(inode, InExtraIsize, 32);
    }

    // Bitmaps, group descriptors, superblock.
    std::vector<std::uint32_t> freeInodes(layout.groups, layout.inodesPerGroup);
    std::vector<std::vector<bool>> inodeBits(layout.groups, std::vector<bool>(layout.inodesPerGroup, false));
    const std::uint32_t lastInode = std::max<std::uint32_t>(inodeOf.back(), FirstFreeInode - 1);
    for (std::uint32_t n = 1; n <= lastInode; ++n)
    {
        inodeBits[(n - 1) / layout.inodesPerGroup][(n - 1) % layout.inodesPerGroup] = true;
        --freeInodes[(n - 1) / layout.inodesPerGroup];
    }
    std::uint64_t totalFreeBlocks = 0;
    std::uint32_t totalFreeInodes = 0;
    for (std::uint32_t g = 0; g < layout.groups; ++g)
    {
        std::span<std::byte> blockBitmap(image.data() + layout.BlockBitmapBlock(g) * bs, bs);
        std::span<std::byte> inodeBitmap(image.data() + layout.InodeBitmapBlock(g) * bs, bs);
        std::uint32_t freeBlocks = 0;
        const std::uint64_t start = layout.GroupStart(g);
        for (std::size_t bit = 0; bit < static_cast<std::size_t>(bs) * 8; ++bit)
        {
            // Bits past the end of the group (or of the file system) are set, as mke2fs does.
            const bool beyond = start + bit >= layout.GroupEnd(g);
            const bool set = beyond || layout.used[static_cast<std::size_t>(start + bit)];
            if (set)
                blockBitmap[bit / 8] |= static_cast<std::byte>(1u << (bit % 8));
            else
                ++freeBlocks;
            const bool inodeSet = bit >= layout.inodesPerGroup || inodeBits[g][bit];
            if (inodeSet)
                inodeBitmap[bit / 8] |= static_cast<std::byte>(1u << (bit % 8));
        }
        totalFreeBlocks += freeBlocks;
        totalFreeInodes += freeInodes[g];

        std::span<std::byte> desc(image.data() + result.groupDescriptorOffset + static_cast<std::uint64_t>(g) * layout.descSize, layout.descSize);
        TestBytes::Put32(desc, GdBlockBitmapLo, static_cast<std::uint32_t>(layout.BlockBitmapBlock(g)));
        TestBytes::Put32(desc, GdInodeBitmapLo, static_cast<std::uint32_t>(layout.InodeBitmapBlock(g)));
        TestBytes::Put32(desc, GdInodeTableLo, static_cast<std::uint32_t>(layout.InodeTableBlock(g)));
        TestBytes::Put16(desc, GdFreeBlocksCountLo, static_cast<std::uint16_t>(freeBlocks));
        TestBytes::Put16(desc, GdFreeInodesCountLo, static_cast<std::uint16_t>(freeInodes[g]));
        TestBytes::Put16(desc, GdUsedDirsCountLo, static_cast<std::uint16_t>(usedDirsPerGroup[g]));
        if (m_options.is64Bit)
        {
            TestBytes::Put32(desc, GdBlockBitmapHi, static_cast<std::uint32_t>(layout.BlockBitmapBlock(g) >> 32));
            TestBytes::Put32(desc, GdInodeBitmapHi, static_cast<std::uint32_t>(layout.InodeBitmapBlock(g) >> 32));
            TestBytes::Put32(desc, GdInodeTableHi, static_cast<std::uint32_t>(layout.InodeTableBlock(g) >> 32));
        }
    }

    std::span<std::byte> sb(image.data() + 1024, 1024);
    TestBytes::Put32(sb, SbInodesCount, inodeCount);
    TestBytes::Put32(sb, SbBlocksCountLo, static_cast<std::uint32_t>(layout.blocks));
    TestBytes::Put32(sb, SbFreeBlocksCountLo, static_cast<std::uint32_t>(totalFreeBlocks));
    TestBytes::Put32(sb, SbFreeInodesCount, totalFreeInodes);
    TestBytes::Put32(sb, SbFirstDataBlock, static_cast<std::uint32_t>(layout.firstData));
    std::uint32_t logBlockSize = 0;
    while ((1024u << logBlockSize) < bs)
        ++logBlockSize;
    TestBytes::Put32(sb, SbLogBlockSize, logBlockSize);
    TestBytes::Put32(sb, SbLogClusterSize, logBlockSize);
    TestBytes::Put32(sb, SbBlocksPerGroup, layout.blocksPerGroup);
    TestBytes::Put32(sb, SbClustersPerGroup, layout.blocksPerGroup);
    TestBytes::Put32(sb, SbInodesPerGroup, layout.inodesPerGroup);
    TestBytes::Put16(sb, SbMagic, 0xEF53);
    TestBytes::Put16(sb, SbState, 1);
    TestBytes::Put16(sb, SbErrors, 1);
    TestBytes::Put32(sb, SbRevLevel, 1);
    TestBytes::Put32(sb, SbFirstIno, FirstFreeInode);
    TestBytes::Put16(sb, SbInodeSize, static_cast<std::uint16_t>(layout.inodeSize));
    TestBytes::Put32(sb, SbFeatureCompat, 0);
    TestBytes::Put32(sb, SbFeatureIncompat, 0x0002 /* filetype */ | 0x0040 /* extents */ | (m_options.is64Bit ? 0x0080 : 0));
    TestBytes::Put32(sb, SbFeatureRoCompat, 0);
    constexpr std::string_view label = "TESTSHARE";
    std::copy_n(reinterpret_cast<const std::byte*>(label.data()), label.size(), sb.begin() + SbVolumeName);
    if (m_options.is64Bit)
    {
        TestBytes::Put16(sb, SbDescSize, 64);
        TestBytes::Put32(sb, SbBlocksCountHi, static_cast<std::uint32_t>(layout.blocks >> 32));
        TestBytes::Put32(sb, SbFreeBlocksCountHi, static_cast<std::uint32_t>(totalFreeBlocks >> 32));
    }
    TestBytes::Put16(sb, SbMinExtraIsize, 32);
    TestBytes::Put16(sb, SbWantExtraIsize, 32);
    return result;
}

} // namespace RetroManagerTests
