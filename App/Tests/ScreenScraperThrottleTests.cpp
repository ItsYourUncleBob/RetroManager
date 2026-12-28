#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "Scraper/ScreenScraper/ScreenScraperFakeClock.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemClock.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

using namespace RetroManager;

namespace
{

using Result = std::expected<ScreenScraperThrottle::Permit, ScreenScraperFailure>;

// One Acquire running on its own thread.
class Waiter
{
public:
    Waiter(ScreenScraperThrottle& throttle, const std::atomic<bool>* cancel = nullptr)
        : m_thread(&Waiter::Run, this, std::ref(throttle), cancel)
    {
    }
    ~Waiter()
    {
        if (m_thread.joinable())
            m_thread.join();
    }
    Waiter(const Waiter&) = delete;
    Waiter& operator=(const Waiter&) = delete;

    // True when the Acquire has returned, waiting up to a while for it.
    bool WaitDone(int milliseconds)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        while (!m_done && std::chrono::steady_clock::now() < end)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return m_done;
    }
    // Still waiting after a short real pause: a blocked Acquire stays blocked.
    bool StaysBlocked() { return !WaitDone(40); }
    bool Succeeded() const { return m_result && m_result->has_value(); }
    ScreenScraperError Error() const { return m_result && !m_result->has_value() ? m_result->error().error : ScreenScraperError::Ok; }
    // Gives the permit up.
    void Release() { m_result.reset(); }

private:
    void Run(ScreenScraperThrottle& throttle, const std::atomic<bool>* cancel)
    {
        m_result.emplace(throttle.Acquire(cancel));
        m_done = true;
    }

    std::optional<Result> m_result;
    std::atomic<bool> m_done{false};
    std::thread m_thread;
};

ScreenScraperUserInfo Limits(int threads, int perMinute, std::int64_t perDay, std::int64_t today)
{
    ScreenScraperUserInfo info;
    info.valid = true;
    info.maxThreads = threads;
    info.requestsPerMinute = perMinute;
    info.maxRequestsPerDay = perDay;
    info.requestsToday = today;
    return info;
}

constexpr int Patience = 5000;

} // namespace

TEST_CASE("ScreenScraperThrottle limits the requests in flight")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(2, 0, 0, 0));
    CHECK(throttle.EffectiveThreads() == 2);

    auto first = throttle.Acquire();
    auto second = throttle.Acquire();
    REQUIRE(first);
    REQUIRE(second);
    CHECK(throttle.InFlight() == 2);

    Waiter third(throttle);
    CHECK(third.StaysBlocked());
    {
        // Giving up one permit lets the third through.
        ScreenScraperThrottle::Permit freed = std::move(*first);
    }
    REQUIRE(third.WaitDone(Patience));
    CHECK(third.Succeeded());
    CHECK(throttle.InFlight() == 2);
    third.Release();
    second->Release();
    CHECK(throttle.InFlight() == 0);
}

TEST_CASE("ScreenScraperThrottle: one request at a time until configured, and a user cap")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    CHECK(throttle.EffectiveThreads() == 1);
    CHECK(throttle.DailyRemaining() == -1);

    throttle.Configure(Limits(6, 0, 0, 0));
    CHECK(throttle.EffectiveThreads() == 6);
    throttle.SetUserThreadCap(2);
    CHECK(throttle.EffectiveThreads() == 2);
    throttle.SetUserThreadCap(10);
    CHECK(throttle.EffectiveThreads() == 6);
    throttle.SetUserThreadCap(0);
    CHECK(throttle.EffectiveThreads() == 6);

    throttle.SetUserThreadCap(1);
    auto one = throttle.Acquire();
    REQUIRE(one);
    Waiter two(throttle);
    CHECK(two.StaysBlocked());
    // Raising the cap wakes the waiter.
    throttle.SetUserThreadCap(0);
    REQUIRE(two.WaitDone(Patience));
    CHECK(two.Succeeded());
}

TEST_CASE("ScreenScraperThrottle limits the requests per rolling minute")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(10, 3, 0, 0));

    // Three requests, one after the other, at t = 0, 10 s and 20 s.
    for (int i = 0; i < 3; ++i)
    {
        auto permit = throttle.Acquire();
        REQUIRE(permit);
        clock.Advance(10000);
    }
    // t = 30 s: the fourth must wait for the first to leave the window (t = 60 s).
    Waiter fourth(throttle);
    CHECK(fourth.StaysBlocked());
    clock.Advance(29999);
    CHECK(fourth.StaysBlocked());
    clock.Advance(1);
    REQUIRE(fourth.WaitDone(Patience));
    CHECK(fourth.Succeeded());
}

TEST_CASE("ScreenScraperThrottle: no per-minute limit when the account reports none")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(1, 0, 0, 0));
    for (int i = 0; i < 200; ++i)
        REQUIRE(throttle.Acquire());
}

TEST_CASE("ScreenScraperThrottle keeps the daily budget")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);

    SUBCASE("budget is the daily limit minus today's requests")
    {
        throttle.Configure(Limits(1, 0, 5, 3));
        CHECK(throttle.DailyRemaining() == 2);
        REQUIRE(throttle.Acquire());
        REQUIRE(throttle.Acquire());
        CHECK(throttle.DailyRemaining() == 0);
        const auto refused = throttle.Acquire();
        REQUIRE_FALSE(refused);
        CHECK(refused.error().error == ScreenScraperError::DailyQuotaExceeded);
        CHECK_FALSE(refused.error().text.empty());
    }
    SUBCASE("a budget already used up")
    {
        throttle.Configure(Limits(1, 0, 100, 100));
        CHECK(throttle.DailyRemaining() == 0);
        CHECK(throttle.Acquire().error().error == ScreenScraperError::DailyQuotaExceeded);
        throttle.Configure(Limits(1, 0, 100, 150));
        CHECK(throttle.DailyRemaining() == 0);
    }
    SUBCASE("no daily limit reported: unlimited")
    {
        throttle.Configure(Limits(1, 0, 0, 12345));
        CHECK(throttle.DailyRemaining() == -1);
        for (int i = 0; i < 50; ++i)
            REQUIRE(throttle.Acquire());
        CHECK(throttle.DailyRemaining() == -1);
    }
    SUBCASE("the server saying the quota is reached ends it at once")
    {
        throttle.Configure(Limits(1, 0, 1000, 0));
        throttle.MarkDailyQuotaReached();
        CHECK(throttle.Acquire().error().error == ScreenScraperError::DailyQuotaExceeded);
    }
    SUBCASE("a waiter learns that the budget ended while it waited")
    {
        throttle.Configure(Limits(1, 0, 1, 0));
        auto only = throttle.Acquire();
        REQUIRE(only);
        Waiter waiting(throttle);
        REQUIRE(waiting.WaitDone(Patience));
        CHECK(waiting.Error() == ScreenScraperError::DailyQuotaExceeded);
    }
}

TEST_CASE("ScreenScraperThrottle::Acquire can be cancelled")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(1, 0, 0, 0));

    SUBCASE("a flag that is already set gives no permit")
    {
        std::atomic<bool> cancel{true};
        const auto refused = throttle.Acquire(&cancel);
        REQUIRE_FALSE(refused);
        CHECK(refused.error().error == ScreenScraperError::Cancelled);
        CHECK(throttle.InFlight() == 0);
        CHECK(throttle.DailyRemaining() == -1);
    }
    SUBCASE("a waiter returns when the flag is set")
    {
        auto holder = throttle.Acquire();
        REQUIRE(holder);
        std::atomic<bool> cancel{false};
        Waiter waiting(throttle, &cancel);
        CHECK(waiting.StaysBlocked());
        cancel = true;
        REQUIRE(waiting.WaitDone(Patience));
        CHECK(waiting.Error() == ScreenScraperError::Cancelled);
        CHECK(throttle.InFlight() == 1);
    }
}

TEST_CASE("ScreenScraperThrottle::Permit moves and releases once")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(3, 0, 0, 0));
    ScreenScraperThrottle::Permit outer;
    {
        auto permit = throttle.Acquire();
        REQUIRE(permit);
        outer = std::move(*permit);
        CHECK(throttle.InFlight() == 1);
    }
    CHECK(throttle.InFlight() == 1);
    outer.Release();
    outer.Release();
    CHECK(throttle.InFlight() == 0);
}

TEST_CASE("ScreenScraperThrottle never lets more than the limit through at once (real clock, many threads)")
{
    ScreenScraperSystemClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(3, 0, 0, 0));
    std::atomic<int> active{0};
    std::atomic<int> highest{0};
    std::atomic<int> completed{0};

    struct Worker
    {
        static void Run(ScreenScraperThrottle& throttle, std::atomic<int>& active, std::atomic<int>& highest, std::atomic<int>& completed)
        {
            for (int i = 0; i < 20; ++i)
            {
                auto permit = throttle.Acquire();
                if (!permit)
                    return;
                const int now = ++active;
                int seen = highest.load();
                while (now > seen && !highest.compare_exchange_weak(seen, now))
                {
                }
                std::this_thread::sleep_for(std::chrono::microseconds(200));
                --active;
                ++completed;
            }
        }
    };
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t)
        threads.emplace_back(&Worker::Run, std::ref(throttle), std::ref(active), std::ref(highest), std::ref(completed));
    for (std::thread& thread : threads)
        thread.join();
    CHECK(completed == 8 * 20);
    CHECK(highest <= 3);
    CHECK(highest >= 1);
    CHECK(throttle.InFlight() == 0);
}

TEST_CASE("ScreenScraperThrottle counts the permits given and the most in use at once, and resets both")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(3, 0, 100, 10));
    CHECK(throttle.PeakInFlight() == 0);
    CHECK(throttle.RequestsMade() == 0);

    {
        auto a = throttle.Acquire();
        auto b = throttle.Acquire();
        REQUIRE(a.has_value());
        REQUIRE(b.has_value());
        CHECK(throttle.InFlight() == 2);
        CHECK(throttle.PeakInFlight() == 2);
        a->Release();
        CHECK(throttle.InFlight() == 1);
        CHECK(throttle.PeakInFlight() == 2);
        auto c = throttle.Acquire();
        REQUIRE(c.has_value());
        CHECK(throttle.PeakInFlight() == 2);
        CHECK(throttle.RequestsMade() == 3);
    }
    CHECK(throttle.InFlight() == 0);
    CHECK(throttle.PeakInFlight() == 2);
    CHECK(throttle.RequestsMade() == 3);

    // A refused request (the quota is used up) is not counted.
    throttle.MarkDailyQuotaReached();
    CHECK_FALSE(throttle.Acquire().has_value());
    CHECK(throttle.RequestsMade() == 3);

    // The counters start again; a permit still in use counts for the new peak.
    throttle.Configure(Limits(3, 0, 100, 10));
    auto held = throttle.Acquire();
    REQUIRE(held.has_value());
    throttle.ResetCounters();
    CHECK(throttle.PeakInFlight() == 1);
    CHECK(throttle.RequestsMade() == 0);
}

TEST_CASE("ScreenScraperThrottle::Live reports the limits and the counters together")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(6, 0, 100, 40));
    auto permit = throttle.Acquire();
    REQUIRE(permit.has_value());
    ScreenScraperLiveSource::Numbers live = throttle.Live();
    CHECK(live.inFlight == 1);
    CHECK(live.threadLimit == 6);
    CHECK(live.accountThreads == 6);
    CHECK(live.peakInFlight == 1);
    CHECK(live.requestsMade == 1);
    CHECK(live.dailyRemaining == 59);

    throttle.SetUserThreadCap(2);
    live = throttle.Live();
    CHECK(live.threadLimit == 2);
    CHECK(live.accountThreads == 6);

    // No daily limit: -1.
    throttle.Configure(Limits(6, 0, 0, 0));
    CHECK(throttle.Live().dailyRemaining == -1);
}

TEST_CASE("ScreenScraperThrottle never has more permits in use than allowed, and the peak shows it")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    throttle.Configure(Limits(2, 0, 0, 0));
    Waiter first(throttle);
    Waiter second(throttle);
    REQUIRE(first.WaitDone(Patience));
    REQUIRE(second.WaitDone(Patience));
    Waiter third(throttle);
    CHECK(third.StaysBlocked());
    CHECK(throttle.InFlight() == 2);
    CHECK(throttle.PeakInFlight() == 2);
    first.Release();
    REQUIRE(third.WaitDone(Patience));
    CHECK(throttle.PeakInFlight() == 2);
    CHECK(throttle.RequestsMade() == 3);
    second.Release();
    third.Release();
}
