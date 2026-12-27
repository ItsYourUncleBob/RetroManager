#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

#include "Error.h"

namespace RetroManager
{

// Whole-file reads and atomic writes of the scrape cache files.
class CacheFileIo
{
public:
    CacheFileIo() = delete;

    // The bytes of the file. An error when it cannot be opened or read.
    [[nodiscard]] static std::expected<std::string, GenericData::Error> ReadAll(const std::filesystem::path& path);

    // Writes `bytes` to `<path>.tmp-<random>` in the same folder (the folder is created when missing), flushes it to the disk and renames it
    // over `path`. When anything fails the temporary file is removed and the old file is untouched.
    [[nodiscard]] static std::expected<void, GenericData::Error> WriteAtomic(const std::filesystem::path& path, std::string_view bytes);
};

} // namespace RetroManager
