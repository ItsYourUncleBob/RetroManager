#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RetroManager
{

// Where the bytes of one file are: runs of blocks, sorted by logical block and not overlapping. Blocks between runs are holes and
// read as zero, as do uninitialised (preallocated) runs. Built by Ext4FileSystem::MapFile and then only read, so one map can serve
// reads from several threads.
class Ext4ExtentMap
{
public:
    struct Run
    {
        std::uint64_t logicalBlock = 0;
        std::uint64_t blockCount = 0;
        // Block number in the file system (partition).
        std::uint64_t physicalBlock = 0;
        bool initialized = true;
    };

    std::uint64_t size = 0;
    std::uint32_t blockSize = 0;
    std::vector<Run> runs;
    // Files that keep their bytes in the inode (inline data, at most 60 bytes) have them here and no runs.
    bool isInline = false;
    std::vector<std::byte> inlineBytes;
};

} // namespace RetroManager
