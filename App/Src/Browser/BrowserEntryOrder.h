#pragma once

#include <vector>

#include "Sources/FileEntry.h"

namespace RetroManager
{

// The order of the browser's tree: folders first (a link to a folder counts as a folder), then names without regard to case, then the
// raw names.
class BrowserEntryOrder
{
public:
    BrowserEntryOrder() = delete;

    [[nodiscard]] static bool IsFolder(const FileEntry& entry) { return entry.kind == FileKind::Directory; }
    [[nodiscard]] static bool Less(const FileEntry& a, const FileEntry& b);
    static void Sort(std::vector<FileEntry>& entries);
};

} // namespace RetroManager
