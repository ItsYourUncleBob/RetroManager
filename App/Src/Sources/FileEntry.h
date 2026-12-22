#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

enum class FileKind
{
    // The path does not exist (or is a symbolic link that leads nowhere: see FileEntry::linkState).
    Missing,
    File,
    Directory,
    // Something else (a device node, a socket, ...).
    Other,
};

// What became of a symbolic link, reported on the entry that is one (FileEntry::isSymlink).
enum class LinkState
{
    // Not a symbolic link.
    None,
    // Followed; kind and size are those of the target.
    Resolved,
    // The target does not exist, or a directory on the way is not one.
    Broken,
    // The link leads back to itself.
    Loop,
    // More links nested than the reader follows (8) or in one lookup (40).
    TooDeep,
};

// One directory entry or one looked-up path, the same for images and folders.
struct FileEntry
{
    // The last path component (empty for the root).
    std::string name;
    FileKind kind = FileKind::Missing;
    // Bytes; 0 for anything but a file.
    std::uint64_t size = 0;
    // Seconds since 1970 of the last modification; 0 when unknown.
    std::int64_t modifiedTime = 0;
    bool isSymlink = false;
    // The text of the link ("../roms/x"), empty when it is not one or the folder source cannot tell.
    std::string linkTarget;
    LinkState linkState = LinkState::None;
};

} // namespace RetroManager
