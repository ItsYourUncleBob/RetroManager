#pragma once

#include <string_view>

namespace RetroManager
{

// Which folders and files the scan never enters.
class FolderSkipList
{
public:
    FolderSkipList() = delete;

    // Names that start with '.' (hidden on the devices; includes ".retromanager"), and media, manual and video folders: "media",
    // "images", "videos", "manuals", "snap", "wheel", "marquee" and every "downloaded_*" (the old import's list; case-insensitive).
    [[nodiscard]] static bool IsSkippedFolder(std::string_view name);
    // Names that start with '.', and "gamelist.xml" (case-insensitive).
    [[nodiscard]] static bool IsSkippedFile(std::string_view name);
};

} // namespace RetroManager
