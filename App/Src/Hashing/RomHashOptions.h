#pragma once

#include <atomic>
#include <cstdint>

namespace RetroManager
{

struct RomHashOptions
{
    // Checked between blocks; when it becomes true the hashing ends with an Error whose message is "Cancelled". May be null.
    const std::atomic<bool>* cancel = nullptr;
    // When not null, every block hashed adds its size, never more than the file's size in all (so a total over many files is the sum
    // of their sizes). Another thread may read it at any time. May be null.
    std::atomic<std::uint64_t>* bytesDone = nullptr;
};

} // namespace RetroManager
