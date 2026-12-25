#pragma once

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "Identify/DatFileRef.h"

namespace RetroManager
{

// The DAT files of the settings, in the order they win in.
struct DatFileList
{
    // The user's files first, then the libretro database's; each group sorted by path (case-insensitive). A file named twice is listed
    // once, in the first group that names it.
    std::vector<DatFileRef> files;
    // Paths that do not exist or cannot be listed.
    std::vector<std::string> problems;
};

// Finds the DAT files: each of the user's paths is a file (taken whatever its extension) or a folder (searched below too for .dat and
// .xml files); the libretro database folder is searched below for .dat files, leaving out the folders rdb, cht, cursors, scripts and
// those that start with a dot. A relative path is relative to the project folder. Reads the folders only; safe from a worker.
class DatFileFinder
{
public:
    DatFileFinder() = delete;

    [[nodiscard]] static DatFileList Find(const std::vector<std::string>& datPaths, const std::string& libretroPath, const std::filesystem::path& projectFolder,
                                          const std::atomic<bool>* cancel = nullptr);
};

} // namespace RetroManager
