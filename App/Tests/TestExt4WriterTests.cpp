// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstddef>

#include "Sources/Ext4Structs.h"
#include "Support/TestBytes.h"
#include "Support/TestExt4Writer.h"

using namespace RetroManager;
using namespace RetroManagerTests;

// The reader's structures against the byte offsets of the kernel documentation, which the test writer spells out by hand
// ("ext4 Data Structures and Algorithms": superblock, group descriptor, inode, extent tree, directory entry).
static_assert(offsetof(Ext4SuperBlock, s_inodes_count) == 0x00);
static_assert(offsetof(Ext4SuperBlock, s_blocks_count_lo) == 0x04);
static_assert(offsetof(Ext4SuperBlock, s_first_data_block) == 0x14);
static_assert(offsetof(Ext4SuperBlock, s_log_block_size) == 0x18);
static_assert(offsetof(Ext4SuperBlock, s_blocks_per_group) == 0x20);
static_assert(offsetof(Ext4SuperBlock, s_inodes_per_group) == 0x28);
static_assert(offsetof(Ext4SuperBlock, s_magic) == 0x38);
static_assert(offsetof(Ext4SuperBlock, s_rev_level) == 0x4C);
static_assert(offsetof(Ext4SuperBlock, s_inode_size) == 0x58);
static_assert(offsetof(Ext4SuperBlock, s_feature_incompat) == 0x60);
static_assert(offsetof(Ext4SuperBlock, s_volume_name) == 0x78);
static_assert(offsetof(Ext4SuperBlock, s_desc_size) == 0xFE);
static_assert(offsetof(Ext4SuperBlock, s_blocks_count_hi) == 0x150);
static_assert(offsetof(Ext4SuperBlock, s_free_blocks_count_hi) == 0x158);
static_assert(offsetof(Ext4GroupDesc, bg_inode_table_lo) == 0x08);
static_assert(offsetof(Ext4GroupDesc, bg_block_bitmap_hi) == 0x20);
static_assert(offsetof(Ext4GroupDesc, bg_inode_table_hi) == 0x28);
static_assert(offsetof(Ext4Inode, i_size_lo) == 0x04);
static_assert(offsetof(Ext4Inode, i_mtime) == 0x10);
static_assert(offsetof(Ext4Inode, i_links_count) == 0x1A);
static_assert(offsetof(Ext4Inode, i_flags) == 0x20);
static_assert(offsetof(Ext4Inode, i_block) == 0x28);
static_assert(offsetof(Ext4Inode, i_size_high) == 0x6C);
static_assert(offsetof(Ext4Inode, i_extra_isize) == 0x80);
static_assert(offsetof(Ext4ExtentHeader, eh_entries) == 2);
static_assert(offsetof(Ext4ExtentHeader, eh_depth) == 6);
static_assert(offsetof(Ext4Extent, ee_len) == 4);
static_assert(offsetof(Ext4Extent, ee_start_hi) == 6);
static_assert(offsetof(Ext4Extent, ee_start_lo) == 8);
static_assert(offsetof(Ext4ExtentIdx, ei_leaf_lo) == 4);
static_assert(offsetof(Ext4ExtentIdx, ei_leaf_hi) == 8);
static_assert(offsetof(Ext4DirEntryHeader, rec_len) == 4);
static_assert(offsetof(Ext4DirEntryHeader, name_len) == 6);
static_assert(offsetof(Ext4DirEntryHeader, file_type) == 7);

TEST_CASE("the test ext4 writer lays the file system out as the kernel documentation describes")
{
    for (const std::uint32_t blockSize : {1024u, 4096u})
    {
        INFO("block size " << blockSize);
        TestExt4Options options;
        options.blockSize = blockSize;
        TestExt4Writer writer(options);
        writer.AddFile("/a.txt", TestBytes::FromText("hello"));
        writer.AddDirectory("/d");
        const TestExt4Image image = writer.Build();
        const std::span<const std::byte> bytes(image.bytes);

        // The superblock is always at byte 1024.
        CHECK(TestBytes::Get16(bytes, 1024 + 0x38) == 0xEF53);
        CHECK(TestBytes::Get32(bytes, 1024 + 0x18) == (blockSize == 1024 ? 0u : 2u));
        // 1 KB blocks: first data block 1 and descriptors in block 2; 4 KB blocks: first data block 0 and descriptors in block 1.
        CHECK(TestBytes::Get32(bytes, 1024 + 0x14) == (blockSize == 1024 ? 1u : 0u));
        CHECK(image.groupDescriptorOffset == (blockSize == 1024 ? 2048u : 4096u));
        // Group 0: descriptors, then block bitmap, inode bitmap, inode table.
        const std::uint32_t firstBlock = blockSize == 1024 ? 3 : 2;
        CHECK(TestBytes::Get32(bytes, image.groupDescriptorOffset + 0x00) == firstBlock);
        CHECK(TestBytes::Get32(bytes, image.groupDescriptorOffset + 0x04) == firstBlock + 1);
        CHECK(TestBytes::Get32(bytes, image.groupDescriptorOffset + 0x08) == firstBlock + 2);
        // The root inode (2) is the second entry of the inode table, and is a directory.
        const std::uint64_t root = image.InodeOffset("/");
        CHECK(root == (firstBlock + 2ull) * blockSize + 256);
        CHECK((TestBytes::Get16(bytes, root) & 0xF000) == 0x4000);
        // The file inode: regular, 5 bytes, the extents flag set, one extent of one block.
        const std::uint64_t file = image.InodeOffset("/a.txt");
        CHECK((TestBytes::Get16(bytes, file) & 0xF000) == 0x8000);
        CHECK(TestBytes::Get32(bytes, file + 0x04) == 5);
        CHECK((TestBytes::Get32(bytes, file + 0x20) & 0x80000) != 0);
        CHECK(TestBytes::Get16(bytes, file + 0x28) == 0xF30A);
        CHECK(TestBytes::Get16(bytes, file + 0x28 + 2) == 1);
        CHECK(TestBytes::Get16(bytes, file + 0x28 + 12 + 4) == 1);
    }
}

TEST_CASE("the test ext4 writer refuses content that does not fit")
{
    TestExt4Options options;
    options.totalBytes = 256 * 1024;
    TestExt4Writer writer(options);
    writer.AddFile("/big.bin", TestBytes::Pattern(1000000, 1));
    CHECK_THROWS(writer.Build());
}
