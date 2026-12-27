#pragma once

#include "Scraper/ScreenScraper/ScreenScraperClock.h"

namespace RetroManager
{

// The real time (std::chrono::steady_clock). A wait lasts at most 50 ms, so a cancel flag is seen quickly.
class ScreenScraperSystemClock : public ScreenScraperClock
{
public:
    std::int64_t NowMs() const override;
    void Wait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, std::int64_t maxMs) override;
};

} // namespace RetroManager
