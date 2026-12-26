#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace RetroManagerTests
{

struct TestExt4Options
{
    std::uint32_t blockSize = 4096;
    // 0: one megabyte per group, so that a file of more than a megabyte crosses a group boundary.
    std::uint32_t blocksPerGroup = 0;
    std::uint32_t inodesPerGroup = 256;
    std::uint32_t inodeSize = 256;
    // 64-bit group descriptors (64 bytes, s_desc_size = 64) and the 64bit feature flag.
    bool is64Bit = false;
    std::uint64_t totalBytes = 6ull * 1024 * 1024;
};

// How the data blocks of a file are spread.
struct TestExt4FileLayout
{
    // 0: as few extents as the block groups allow; otherwise at most this many blocks per extent.
    std::uint32_t maxBlocksPerExtent = 0;
    // Leave one unused block between extents (so that the extents are not adjacent).
    bool gapBetweenExtents = false;
    // Leave a hole (blocks that are not stored and read as zero) as long as the extent before it, after every extent that is not the
    // last; the bytes the caller gives for the hole are not written, so they should be zero. Needs maxBlocksPerExtent.
    bool holeBetweenExtents = false;
};

// A finished image and where its parts are, for tests that inspect or damage it.
struct TestExt4Image
{
    std::vector<std::byte> bytes;
    std::uint32_t blockSize = 0;
    std::uint32_t inodeSize = 0;
    std::uint32_t inodesPerGroup = 0;
    std::uint32_t groupCount = 0;
    // Byte offset of the group descriptor table.
    std::uint64_t groupDescriptorOffset = 0;
    std::vector<std::uint64_t> inodeTableBlocks;
    // Inode number by cleaned path ("/roms/snes/Game.sfc"); the root is "/".
    std::unordered_map<std::string, std::uint32_t> inodeNumbers;

    // Byte offset of the inode of the path.
    std::uint64_t InodeOffset(const std::string& path) const;
};

// A small ext4 writer for the tests only: builds an image in memory from a made-up tree. The format is written from the
// kernel's documentation ("ext4 Data Structures and Algorithms"), with the byte offsets of every field spelled out below
// instead of the structures the reader uses, so that a misreading of the format in the reader is not repeated here.
//
// What it writes: the extents, filetype and (optionally) 64bit features, one superblock (no backups), group descriptors, bitmaps,
// inode tables, linear directories, fast and block symbolic links. No journal, no checksums, no htree, no lost+found.
// An old (Ext4Writer of RetroTools) writer was the reference for the layout; this one is reduced and rewritten.
class TestExt4Writer
{
public:
    explicit TestExt4Writer(TestExt4Options options);

    // Parents are created as needed.
    void AddDirectory(std::string_view path);
    void AddFile(std::string_view path, std::vector<std::byte> bytes, TestExt4FileLayout layout = {});
    void AddSymlink(std::string_view path, std::string_view target);

    // Lays everything out. Throws std::logic_error when the content does not fit (a mistake in the test).
    TestExt4Image Build() const;

private:
    enum class Kind
    {
        Directory,
        File,
        Symlink
    };
    struct Node
    {
        std::string name;
        Kind kind = Kind::Directory;
        std::vector<std::byte> data;
        std::string target;
        TestExt4FileLayout layout;
        std::vector<std::size_t> children;
    };

    std::size_t EnsureDirectory(const std::vector<std::string>& parts);
    std::size_t AddNode(std::string_view path, Kind kind);

    TestExt4Options m_options;
    std::vector<Node> m_nodes;
};

} // namespace RetroManagerTests
