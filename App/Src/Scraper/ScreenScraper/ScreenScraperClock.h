#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace RetroManager
{

// The time source of the request throttle, so that tests need not sleep.
class ScreenScraperClock
{
public:
    virtual ~ScreenScraperClock() = default;

    // Milliseconds on a clock that never goes back; the zero point is arbitrary.
    virtual std::int64_t NowMs() const = 0;

    // Called with lock held, by a thread that has to wait for time to pass or for a notify on cv. Returns, with lock held again, after at
    // most about maxMs (and soon enough that the caller can look at its cancel flag); it may return early or without a notify.
    virtual void Wait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, std::int64_t maxMs) = 0;
};

} // namespace RetroManager
