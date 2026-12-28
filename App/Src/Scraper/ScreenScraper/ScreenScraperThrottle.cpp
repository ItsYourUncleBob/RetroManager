#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

#include <algorithm>

#include "Scraper/ScreenScraper/ScreenScraperErrors.h"

namespace RetroManager
{

namespace
{

constexpr std::int64_t WindowMs = 60000;

} // namespace

ScreenScraperThrottle::Permit& ScreenScraperThrottle::Permit::operator=(Permit&& other) noexcept
{
    if (this != &other)
    {
        Release();
        m_throttle = other.m_throttle;
        other.m_throttle = nullptr;
    }
    return *this;
}

void ScreenScraperThrottle::Permit::Release()
{
    if (m_throttle != nullptr)
    {
        m_throttle->ReleaseOne();
        m_throttle = nullptr;
    }
}

void ScreenScraperThrottle::Configure(const ScreenScraperUserInfo& info)
{
    {
        const std::lock_guard lock(m_mutex);
        m_maxThreads = std::max(1, info.maxThreads);
        m_requestsPerMinute = std::max(0, info.requestsPerMinute);
        m_dailyRemaining = info.maxRequestsPerDay > 0 ? std::max<std::int64_t>(0, info.maxRequestsPerDay - info.requestsToday) : -1;
    }
    m_changed.notify_all();
}

void ScreenScraperThrottle::SetUserThreadCap(int cap)
{
    {
        const std::lock_guard lock(m_mutex);
        m_userCap = std::max(0, cap);
    }
    m_changed.notify_all();
}

void ScreenScraperThrottle::MarkDailyQuotaReached()
{
    {
        const std::lock_guard lock(m_mutex);
        m_dailyRemaining = 0;
    }
    m_changed.notify_all();
}

int ScreenScraperThrottle::EffectiveThreadsLocked() const
{
    return m_userCap > 0 ? std::min(m_userCap, m_maxThreads) : m_maxThreads;
}

int ScreenScraperThrottle::EffectiveThreads() const
{
    const std::lock_guard lock(m_mutex);
    return EffectiveThreadsLocked();
}

std::int64_t ScreenScraperThrottle::DailyRemaining() const
{
    const std::lock_guard lock(m_mutex);
    return m_dailyRemaining;
}

int ScreenScraperThrottle::InFlight() const
{
    const std::lock_guard lock(m_mutex);
    return m_inFlight;
}

int ScreenScraperThrottle::PeakInFlight() const
{
    const std::lock_guard lock(m_mutex);
    return m_peakInFlight;
}

long long ScreenScraperThrottle::RequestsMade() const
{
    const std::lock_guard lock(m_mutex);
    return m_requestsMade;
}

void ScreenScraperThrottle::ResetCounters()
{
    const std::lock_guard lock(m_mutex);
    m_peakInFlight = m_inFlight;
    m_requestsMade = 0;
}

ScreenScraperLiveSource::Numbers ScreenScraperThrottle::Live() const
{
    const std::lock_guard lock(m_mutex);
    Numbers numbers;
    numbers.inFlight = m_inFlight;
    numbers.threadLimit = EffectiveThreadsLocked();
    numbers.accountThreads = m_maxThreads;
    numbers.peakInFlight = m_peakInFlight;
    numbers.requestsMade = m_requestsMade;
    numbers.dailyRemaining = m_dailyRemaining;
    return numbers;
}

void ScreenScraperThrottle::ReleaseOne()
{
    {
        const std::lock_guard lock(m_mutex);
        --m_inFlight;
    }
    m_changed.notify_all();
}

std::expected<ScreenScraperThrottle::Permit, ScreenScraperFailure> ScreenScraperThrottle::Acquire(const std::atomic<bool>* cancel)
{
    std::unique_lock lock(m_mutex);
    for (;;)
    {
        if (cancel != nullptr && cancel->load())
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::Cancelled, 0, std::string(ScreenScraperErrors::Describe(ScreenScraperError::Cancelled))});
        if (m_dailyRemaining == 0)
        {
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::DailyQuotaExceeded, 0,
                                                        std::string(ScreenScraperErrors::Describe(ScreenScraperError::DailyQuotaExceeded))});
        }

        const std::int64_t now = m_clock.NowMs();
        while (!m_recent.empty() && m_recent.front() <= now - WindowMs)
            m_recent.pop_front();

        // How long to wait at most: until a permit is released (notified, so a long time) or the oldest permit leaves the window.
        std::int64_t waitMs = 1000;
        if (m_inFlight < EffectiveThreadsLocked())
        {
            if (m_requestsPerMinute <= 0 || static_cast<int>(m_recent.size()) < m_requestsPerMinute)
            {
                ++m_inFlight;
                m_peakInFlight = std::max(m_peakInFlight, m_inFlight);
                ++m_requestsMade;
                m_recent.push_back(now);
                if (m_dailyRemaining > 0)
                    --m_dailyRemaining;
                return Permit(this);
            }
            waitMs = m_recent.front() + WindowMs - now;
        }
        m_clock.Wait(m_changed, lock, waitMs);
    }
}

} // namespace RetroManager
