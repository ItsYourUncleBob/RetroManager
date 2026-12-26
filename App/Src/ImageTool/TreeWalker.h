#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ImageTool/PathFilter.h"
#include "ImageTool/TreeWalkItem.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Walks the folder of a source depth first, folders before what is in them, each folder in the source's order (by name). Written as
// an iterator (call Next until it is false) so that a caller can write each item as it comes, however large the tree.
//
// Items that are wanted by the filter (PathFilter, on the path below the folder) are returned; a folder that is not wanted (an
// include pattern does not match it) is still walked into, a folder that is excluded is not. A symbolic link is returned (with the
// kind of its target) and never walked into. The walked folder itself is not returned. A folder that cannot be read is returned
// once as a failed item and the walk goes on. `recursive` false lists only the folder itself.
class TreeWalker
{
public:
    // `root` is a cleaned share path of a folder (checked by the caller).
    TreeWalker(const FileSource& source, std::string root, bool recursive, PathFilter filter);

    // The next wanted item; false at the end.
    [[nodiscard]] bool Next(TreeWalkItem& item);

private:
    struct Level
    {
        std::string path;
        std::string relative;
        std::vector<FileEntry> entries;
        std::size_t next = 0;
    };

    // Reads a folder; on failure fills `failure` and returns false.
    bool Push(std::string path, std::string relative, TreeWalkItem& failure);

    const FileSource& m_source;
    std::string m_root;
    bool m_recursive;
    PathFilter m_filter;
    std::vector<Level> m_stack;
    bool m_started = false;
    // A failure to read a folder that was found with an item that is returned first.
    std::optional<TreeWalkItem> m_pending;
};

} // namespace RetroManager
