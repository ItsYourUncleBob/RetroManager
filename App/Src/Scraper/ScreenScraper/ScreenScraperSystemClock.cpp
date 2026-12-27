#include "Scraper/ScreenScraper/ScreenScraperSystemClock.h"

#include <algorithm>
#include <chrono>

namespace RetroManager
{

std::int64_t ScreenScraperSystemClock::NowMs() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void ScreenScraperSystemClock::Wait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, std::int64_t maxMs)
{
    cv.wait_for(lock, std::chrono::milliseconds(std::clamp<std::int64_t>(maxMs, 1, 50)));
}

} // namespace RetroManager
