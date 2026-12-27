#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "Sources/FileSource.h"

namespace RetroManager
{

// One file to copy from a source to the destination.
struct ExportCopyRequest
{
    const FileSource* source = nullptr;
    std::string sharePath;
    std::filesystem::path target;
    // The size the source file had when the plan was made; a different number of bytes read is a failure.
    std::uint64_t expectedSize = 0;
    // The modification time (seconds since 1970) the written file gets; 0: leave it as written.
    std::int64_t time = 0;
    // True when a file already at the target may be replaced (the plan said Replace); false for an Add: a file that appeared meanwhile is
    // never touched.
    bool replace = false;
    // Hash the bytes as they are read and again as they are read back from the destination, and compare.
    bool verify = false;
};

} // namespace RetroManager
