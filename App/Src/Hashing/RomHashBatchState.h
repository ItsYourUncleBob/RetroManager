#pragma once

#include <atomic>
#include <cstdint>

namespace RetroManager
{

// What a batch and its tasks share (the tasks never refer to the batch).
struct RomHashBatchState
{
    std::atomic<bool> cancelled {false};
    std::atomic<std::uint64_t> bytesDone {0};
};

} // namespace RetroManager
