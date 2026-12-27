#pragma once

#include <atomic>

#include "Scraper/ScreenScraper/ScreenScraperClock.h"

namespace RetroManager
{

// A clock for tests: time moves only when Advance says so. A waiting thread polls every millisecond of real time, so it notices the
// new time (and its cancel flag) at once.
class ScreenScraperFakeClock : public ScreenScraperClock
{
public:
    void Advance(std::int64_t ms) { m_nowMs += ms; }

    std::int64_t NowMs() const override { return m_nowMs; }
    void Wait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, std::int64_t maxMs) override;

private:
    std::atomic<std::int64_t> m_nowMs = 1000000;
};

} // namespace RetroManager
