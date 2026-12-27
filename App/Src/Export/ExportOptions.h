#pragma once

#include <cstddef>

namespace RetroManager
{

// Switches of the executor.
struct ExportOptions
{
    // Read the written file back and compare its hashes with those of the bytes read from the source. Off by default: it reads every
    // copied byte a second time and hashes it three ways (about 130 MB/s per thread); the size is always checked.
    bool verify = false;
    // The manifest is saved while files land, after this many files or this many seconds, whichever comes first, so that an interrupted
    // export is resumed by the next one.
    std::size_t manifestSaveFiles = 500;
    double manifestSaveSeconds = 5.0;
};

} // namespace RetroManager
