#pragma once

#include <array>
#include <cstdint>

#include "Sources/Ext4Structs.h"

namespace RetroManager
{

// What the reader keeps of an inode: the fields it uses, already combined (64-bit size) and checked against the geometry.
struct Ext4InodeInfo
{
    std::uint32_t number = 0;
    std::uint16_t mode = 0;
    std::uint32_t flags = 0;
    std::uint64_t size = 0;
    // Seconds since 1970.
    std::int64_t modifiedTime = 0;
    std::uint16_t linkCount = 0;
    // i_block: the extent tree root, or the text of a fast symlink, or inline data.
    std::array<std::byte, 60> block{};

    std::uint16_t Type() const { return mode & Ext4::ModeTypeMask; }
    bool IsDirectory() const { return Type() == Ext4::ModeDirectory; }
    bool IsRegularFile() const { return Type() == Ext4::ModeRegular; }
    bool IsSymlink() const { return Type() == Ext4::ModeSymlink; }
    bool UsesExtents() const { return (flags & Ext4::ExtentsFl) != 0; }
    bool HasInlineData() const { return (flags & Ext4::InlineDataFl) != 0; }
};

} // namespace RetroManager
