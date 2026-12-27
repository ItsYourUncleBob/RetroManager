#pragma once

#include <cstdint>

namespace RetroManager
{

// What is at a path of the destination.
struct ExportDestinationFile
{
    bool exists = false;
    // True for a folder (size and time are not meaningful then).
    bool isDirectory = false;
    std::uint64_t size = 0;
    // Seconds since 1970.
    std::int64_t time = 0;
};

} // namespace RetroManager
