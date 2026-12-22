#pragma once

#include <cstdint>
#include <string>

#include "Hashing/RomHashResult.h"

namespace RetroManager
{

// What the index knows about one file: its identity (size and time) and the hashes found for it.
struct RomIndexEntry
{
    // The key: a path the caller chooses and always writes the same way for the same file, relative to the root of the source
    // (for example "snes/Example Quest.zip"); case-sensitive.
    std::string relativePath;
    std::uint64_t size = 0;
    // Seconds since 1970 as the source reports them.
    std::int64_t modifiedTime = 0;
    RomHashResult hash;
};

} // namespace RetroManager
