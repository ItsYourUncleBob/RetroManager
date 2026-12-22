#pragma once

#include <atomic>
#include <cstdint>

namespace RetroManager
{

// What a job on the main thread and its worker task share: the cancel flag the worker polls and the counters the job reports. Held by
// shared_ptr by both sides, so the task may outlive the job.
struct BrowserTaskState
{
    std::atomic<bool> cancel{false};
    // Set by the task when its work is over (whatever came of it): the job that shows it then ends.
    std::atomic<bool> finished{false};
    std::atomic<std::uint64_t> bytesDone{0};
    std::atomic<std::uint64_t> bytesTotal{0};
    std::atomic<std::uint64_t> filesDone{0};
    std::atomic<std::uint64_t> filesTotal{0};

    // 0..1 by bytes; below 0 while the total is unknown.
    [[nodiscard]] float Fraction() const
    {
        const std::uint64_t total = bytesTotal.load();
        if (total == 0)
            return -1.0f;
        const std::uint64_t done = bytesDone.load();
        return done >= total ? 1.0f : static_cast<float>(static_cast<double>(done) / static_cast<double>(total));
    }
};

} // namespace RetroManager
