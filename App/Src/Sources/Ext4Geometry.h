#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// The file system geometry read from the superblock and checked (from the old Ext4Geometry). Plain numbers; Ext4FileSystem keeps
// one.
struct Ext4Geometry
{
    std::uint32_t blockSize = 4096;
    std::uint64_t blockCount = 0;
    std::uint32_t inodeCount = 0;
    std::uint32_t inodesPerGroup = 0;
    std::uint32_t blocksPerGroup = 0;
    std::uint32_t inodeSize = 256;
    std::uint32_t firstDataBlock = 0;
    std::uint32_t groupCount = 0;
    // Bytes per group descriptor: 32, or s_desc_size (at least 64) with the 64bit feature.
    std::uint32_t groupDescSize = 32;
    bool is64Bit = false;
    // Directory entries carry a file type (the filetype feature); without it names may be 16 bits long and the type is in the inode.
    bool hasFileType = true;
    std::uint64_t freeBlockCount = 0;
    std::string volumeName;

    // The group descriptor table starts in the block after the superblock: block 2 when the block size is 1024 (block 0 is the boot
    // block, block 1 the superblock), block 1 for larger blocks (the superblock is inside block 0). The old reader used block 1 for
    // both, which read the superblock as descriptors on 1 KB file systems.
    static constexpr std::uint64_t GroupDescriptorTableBlock(std::uint32_t blockSize) { return blockSize == 1024 ? 2 : 1; }

    std::uint64_t GroupDescriptorTableOffset() const { return GroupDescriptorTableBlock(blockSize) * blockSize; }
};

} // namespace RetroManager
