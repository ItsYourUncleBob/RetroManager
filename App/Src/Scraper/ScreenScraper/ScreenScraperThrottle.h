#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <expected>
#include <mutex>

#include "Scraper/ScreenScraper/ScreenScraperClock.h"
#include "Scraper/ScreenScraper/ScreenScraperFailure.h"
#include "Scraper/ScreenScraper/ScreenScraperLiveSource.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"

namespace RetroManager
{

// Keeps a run inside the account's limits. Every worker takes a permit (Acquire) before each ScreenScraper request and lets it go when
// the request is done. A permit is given only when
// - fewer than the allowed number of requests are in flight (the account's maxthreads, or the lower cap the user set),
// - fewer than requestsPerMinute permits were given in the last 60 seconds (when the account reports such a limit), and
// - the day's budget is not used up (maxRequestsPerDay minus the requests already made today, counted here as permits are given).
// Safe to use from any number of threads.
class ScreenScraperThrottle : public ScreenScraperLiveSource
{
public:
    // The proof of a permit; giving it up (destruction) frees the place for another request.
    class Permit
    {
    public:
        Permit() = default;
        Permit(Permit&& other) noexcept : m_throttle(other.m_throttle) { other.m_throttle = nullptr; }
        Permit& operator=(Permit&& other) noexcept;
        Permit(const Permit&) = delete;
        Permit& operator=(const Permit&) = delete;
        ~Permit() { Release(); }

        // Gives the permit up early.
        void Release();

    private:
        friend class ScreenScraperThrottle;
        explicit Permit(ScreenScraperThrottle* throttle) : m_throttle(throttle) {}
        ScreenScraperThrottle* m_throttle = nullptr;
    };

    // The clock must outlive the throttle. Until Configure: one request at a time, no per-minute limit, no daily limit.
    explicit ScreenScraperThrottle(ScreenScraperClock& clock) : m_clock(clock) {}
    ScreenScraperThrottle(const ScreenScraperThrottle&) = delete;
    ScreenScraperThrottle& operator=(const ScreenScraperThrottle&) = delete;

    // Takes the limits of the account: maxThreads (at least 1), requestsPerMinute (0: none), and the day's budget
    // maxRequestsPerDay - requestsToday, at least 0 (maxRequestsPerDay 0: unlimited). Requests already in flight are not affected.
    void Configure(const ScreenScraperUserInfo& info);
    // A lower number of simultaneous requests than the account allows; 0 removes the cap.
    void SetUserThreadCap(int cap);

    // Waits for a permit. Failures: Cancelled when cancel is set (checked before anything is given), DailyQuotaExceeded when the day's
    // budget is used up (no request may be sent: the caller stops using ScreenScraper for the run).
    [[nodiscard]] std::expected<Permit, ScreenScraperFailure> Acquire(const std::atomic<bool>* cancel = nullptr);

    // The server said the daily quota is reached (HTTP 430): no more permits are given until Configure.
    void MarkDailyQuotaReached();

    // The requests that may still be made today, or -1 when there is no daily limit.
    [[nodiscard]] std::int64_t DailyRemaining() const;
    // Permits in use now.
    [[nodiscard]] int InFlight() const;
    // The number of simultaneous requests allowed now.
    [[nodiscard]] int EffectiveThreads() const;

    // The most permits in use at once, and the permits given, since the last ResetCounters. The throttle may live across runs (it belongs
    // to the services of a job), so each run resets them when it starts.
    [[nodiscard]] int PeakInFlight() const;
    [[nodiscard]] long long RequestsMade() const;
    // The peak starts again from the permits in use now; the requests made start at 0.
    void ResetCounters();
    // All the numbers the progress display shows, read under one lock.
    [[nodiscard]] Numbers Live() const override;

private:
    void ReleaseOne();
    int EffectiveThreadsLocked() const;

    ScreenScraperClock& m_clock;
    mutable std::mutex m_mutex;
    std::condition_variable m_changed;
    int m_maxThreads = 1;
    int m_userCap = 0;
    int m_requestsPerMinute = 0;
    // -1: no daily limit.
    std::int64_t m_dailyRemaining = -1;
    int m_inFlight = 0;
    int m_peakInFlight = 0;
    long long m_requestsMade = 0;
    // When each permit of the last minute was given.
    std::deque<std::int64_t> m_recent;
};

} // namespace RetroManager
