#pragma once

#include <cstdint>
#include <string>

#include "Sources/Ext4InodeInfo.h"

namespace RetroManager
{

// The outcome of looking a path up in an ext4 file system. Damage to the file system is not an outcome but an Error; these are the
// ordinary answers, including every way a symbolic link can fail to resolve.
enum class Ext4PathStatus
{
    Found,
    // A component does not exist.
    NotFound,
    // A component that is not the last is not a directory.
    NotADirectory,
    // A symbolic link on the path points at something that does not exist or is not a directory where one is needed.
    BrokenLink,
    // A symbolic link leads back to itself, directly or through other links.
    LinkLoop,
    // The links are nested deeper than Ext4PathResolver::MaxLinkDepth, or more than MaxLinkCount were followed.
    LinkTooDeep,
};

struct Ext4PathResult
{
    Ext4PathStatus status = Ext4PathStatus::NotFound;
    // When Found: the inode the path leads to (after following links) ...
    Ext4InodeInfo inode;
    // ... and its path with every link resolved, "/" rooted ("/" for the root).
    std::string resolvedPath;
    // True when the last component of the path as given is a symbolic link (whether or not it resolved), and its text.
    bool finalIsSymlink = false;
    std::string linkTarget;
};

} // namespace RetroManager
