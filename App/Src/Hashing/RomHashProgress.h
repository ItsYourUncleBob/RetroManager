#pragma once

#include <cstddef>
#include <cstdint>

namespace RetroManager
{

struct RomHashProgress
{
    std::size_t filesTotal = 0;
    // Files delivered so far (hashed, from the index, failed or cancelled).
    std::size_t filesDone = 0;
    // The sizes of the files in the batch, and how many of those bytes have been read or skipped (a file found in the index counts as
    // read). A file that failed may leave bytesDone below bytesTotal.
    std::uint64_t bytesTotal = 0;
    std::uint64_t bytesDone = 0;
    // Every outcome has been delivered.
    bool finished = false;
    bool cancelled = false;
};

} // namespace RetroManager
