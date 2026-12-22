#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// One live entry of a directory block. The name is the raw name bytes (UTF-8 in practice) and is never empty, never contains '/' or
// NUL; "." and ".." are included as the file system stores them.
struct Ext4DirEntry
{
    std::string name;
    std::uint32_t inode = 0;
    // The file_type byte (Ext4::FtRegular, ...); Ext4::FtUnknown when the file system has none.
    std::uint8_t fileType = 0;
};

} // namespace RetroManager
