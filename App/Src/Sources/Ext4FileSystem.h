#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Sources/Ext4DirEntry.h"
#include "Sources/Ext4ExtentMap.h"
#include "Sources/Ext4Geometry.h"
#include "Sources/Ext4InodeInfo.h"
#include "Sources/Ext4PathResult.h"
#include "Sources/ImageRegion.h"

namespace RetroManager
{

// An ext4 file system inside an ImageRegion, read only (from the old Ext4Reader and Ext4Geometry). Nothing is cached and nothing
// changes after Open, so every method is const and may be called from any number of threads at once (the reads underneath are
// serialised by ImageFile). The ImageFile behind the region must outlive the file system.
//
// What is supported: the extents feature (inodes with the extents flag, any tree depth), 32-bit and 64-bit group descriptors,
// block sizes 1 KB to 64 KB, htree directories (read linearly), fast symbolic links, inline data of at most 60 bytes in a file.
// What is not, with an Error that says so: inodes with an old block map (no extents flag, ext2 and ext3 files), the compression,
// meta_bg, journal device and encryption features, inline data that overflows into extended attributes, inline directories.
// Checksums are not verified.
//
// Every value read from the disk is checked before it is used (sizes, block numbers, record lengths, inode numbers); damaged or
// truncated data is an Error naming what was being read and where.
class Ext4FileSystem
{
public:
    // Reads and checks the superblock and the group descriptor table. `mountPoint` is where the system that wrote the image mounts it
    // (Batocera: "/userdata"); an absolute symbolic link below it is followed from the file system root ("/userdata/roms" is "/roms").
    static std::expected<std::unique_ptr<Ext4FileSystem>, GenericData::Error> Open(const ImageRegion& region, std::string mountPoint = {});

    const Ext4Geometry& Geometry() const { return m_geometry; }
    const std::string& MountPoint() const { return m_mountPoint; }

    // The inode with this number (1 to the inode count).
    std::expected<Ext4InodeInfo, GenericData::Error> ReadInode(std::uint32_t number) const;

    // The entries of a directory in on-disk order, "." and ".." included.
    std::expected<std::vector<Ext4DirEntry>, GenericData::Error> ReadDirectory(const Ext4InodeInfo& directory) const;

    // The text of a symbolic link.
    std::expected<std::string, GenericData::Error> ReadLinkTarget(const Ext4InodeInfo& link) const;

    // Looks a path up: "/" rooted, components separated by '/', "." and ".." understood (".." at the root stays there). Symbolic
    // links on the way are followed, relative and absolute, up to eight nested and forty in all; the last one only when
    // `followFinalLink`. A failed lookup is a result (see Ext4PathStatus); an Error means the file system is damaged.
    std::expected<Ext4PathResult, GenericData::Error> ResolvePath(std::string_view path, bool followFinalLink = true) const;

    // Where the bytes of a file are.
    std::expected<Ext4ExtentMap, GenericData::Error> MapFile(const Ext4InodeInfo& file) const;

    // Reads up to out.size() bytes of the file from `offset` and returns how many were read: fewer only at the end of the file, 0 at
    // or past it. Holes and uninitialised extents read as zero.
    std::expected<std::size_t, GenericData::Error> ReadFileBytes(const Ext4ExtentMap& map, std::uint64_t offset, std::span<std::byte> out) const;

    // The bytes of one block of the file system.
    std::expected<std::vector<std::byte>, GenericData::Error> ReadBlock(std::uint64_t block, std::string_view what) const;

private:
    Ext4FileSystem() = default;

    // Appends the runs of the extent tree node in `node` (the 60 bytes of i_block, or a whole block).
    std::expected<void, GenericData::Error> ReadExtentNode(std::span<const std::byte> node, int expectedDepth, std::uint32_t inode,
                                                           std::vector<Ext4ExtentMap::Run>& runs) const;
    std::expected<void, GenericData::Error> ParseDirectoryBlock(std::span<const std::byte> block, std::uint64_t blockNumber,
                                                                std::vector<Ext4DirEntry>& entries) const;

    ImageRegion m_region;
    Ext4Geometry m_geometry;
    std::string m_mountPoint;
    // Block number of the inode table of each group.
    std::vector<std::uint64_t> m_inodeTables;
};

} // namespace RetroManager
