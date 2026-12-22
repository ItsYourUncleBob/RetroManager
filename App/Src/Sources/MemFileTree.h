#pragma once

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Sources/CancelCheck.h"
#include "Sources/FileEntry.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// One node of a MemFileTree.
struct MemFileNode
{
    FileEntry entry;
    // Sorted by name. For a directory that was not read (see Build) `childrenLoaded` is false and `children` is empty.
    std::vector<std::unique_ptr<MemFileNode>> children;
    bool childrenLoaded = true;
};

// A snapshot of the part of a FileSource below a directory: names, kinds, sizes and times, no file bytes (from the old MemFileTree).
// It exists so that a caller who asks about thousands of paths (is the media file there?) walks the source once instead of reading
// a directory per question. It never changes after Build, so it may be read from several threads at once; it does not follow the
// source when the source changes. Share paths are the source's own.
//
// Symbolic links to directories are listed (isSymlink, kind Directory) but not descended into, so a link back up the tree cannot
// make the walk endless.
class MemFileTree
{
public:
    // Reads the directory `root` and everything below it, to `maxDepth` levels (negative: all; 0: just the entries of `root`).
    // Directories below that depth have childrenLoaded = false. `cancel` (may be null) is asked at each directory; a cancelled
    // build is an Error saying so. Damage in the source is an Error naming the directory.
    static std::expected<MemFileTree, GenericData::Error> Build(const FileSource& source, std::string_view root = "/", int maxDepth = -1,
                                                                const CancelCheck* cancel = nullptr);

    // The root's share path as cleaned.
    const std::string& RootPath() const { return m_rootPath; }

    // The node at the path (cleaned, under RootPath), or null.
    const MemFileNode* Find(std::string_view sharePath) const;
    bool Exists(std::string_view sharePath) const { return Find(sharePath) != nullptr; }
    bool IsFile(std::string_view sharePath) const;
    bool IsDirectory(std::string_view sharePath) const;
    // The size of a file, or -1.
    std::int64_t FileSize(std::string_view sharePath) const;
    // The children of a directory (empty for a file, a missing path or a directory that was not read).
    std::vector<const MemFileNode*> Children(std::string_view sharePath) const;

    // Files and directories in the tree, the root not counted.
    std::size_t NodeCount() const { return m_nodeCount; }
    // The sum of the sizes of all files.
    std::uint64_t TotalFileBytes() const { return m_totalBytes; }

private:
    MemFileTree() = default;

    static std::expected<void, GenericData::Error> ReadDirectory(const FileSource& source, const std::string& path, MemFileNode& node,
                                                                 int depthLeft, const CancelCheck* cancel, MemFileTree& tree);

    std::string m_rootPath;
    std::unique_ptr<MemFileNode> m_root;
    std::size_t m_nodeCount = 0;
    std::uint64_t m_totalBytes = 0;
};

} // namespace RetroManager
