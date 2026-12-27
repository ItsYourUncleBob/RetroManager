#include "Scraper/ScreenScraper/ScreenScraperFakeClock.h"

#include <chrono>

namespace RetroManager
{

void ScreenScraperFakeClock::Wait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, std::int64_t)
{
    cv.wait_for(lock, std::chrono::milliseconds(1));
}

} // namespace RetroManager
