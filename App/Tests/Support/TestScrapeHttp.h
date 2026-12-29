#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <expected>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "GDHttpClient.h"
#include "GDHttpDownloadFile.h"
#include "GDHttpProgress.h"

namespace RetroManagerTests
{

// An HTTP client for the scrape tests: no network; answers by what the URL contains (the first route that matches wins, in the order they were
// added), so any number of threads may ask in any order. A route answers with a fixed result, or with a sequence (each request takes the next,
// the last one is repeated). Every request is recorded. A request that matches no route is an error (and counted).
class TestScrapeHttp : public GenericData::GDHttpClient
{
public:
    using Result = std::expected<GenericData::GDHttpResponse, GenericData::Error>;

    static Result Answer(int status, std::string body);
    static Result Fail(const std::string& message);

    void Route(std::string urlContains, Result result);
    void RouteSequence(std::string urlContains, std::vector<Result> results);
    // Every request is an error.
    void FailEverything(bool fail) { m_failAll = fail; }
    // After `count` requests the flag is set (as a person pressing Cancel would).
    void CancelAfter(std::size_t count, std::atomic<bool>* flag);

    // A Download sets lag (as a person pressing Cancel would) once ytes of the body are written, so a test cancels in the middle of a file.
    void CancelDownloadAfterBytes(std::uint64_t bytes, std::atomic<bool>* flag);
    // The bytes a Download writes per step (the listener is told after each).
    static constexpr std::size_t DownloadChunk = 4096;

    // The URLs received, oldest first.
    [[nodiscard]] std::vector<std::string> Urls() const;
    [[nodiscard]] std::size_t Total() const;
    [[nodiscard]] std::size_t Count(std::string_view urlContains) const;
    // The requests that asked for a limited body (the peeks); the biggest limit asked is in `BiggestLimit`.
    [[nodiscard]] std::size_t CountLimited() const;
    // The most requests that were in flight together (every answer takes a few milliseconds).
    [[nodiscard]] int MaxConcurrent() const;
    // The requests being answered now.
    [[nodiscard]] int InFlightNow() const { return m_inFlight.load(); }
    // While held, a request waits (counted as in flight) before it is answered; Hold(false) lets all of them go. For tests that look at a
    // run while its requests are under way. Always Hold(false) before the object goes away.
    void Hold(bool hold);
    // True when `count` requests are in flight, waiting up to `milliseconds` for it.
    [[nodiscard]] bool WaitForInFlight(int count, int milliseconds) const;
    [[nodiscard]] std::uint64_t BiggestLimit() const;
    // The User-Agent of every request must be this (the test of the softname); empty when all were.
    [[nodiscard]] std::string WrongUserAgent(std::string_view expected) const;
    void Clear();

    Result Send(const GenericData::GDHttpRequest& request, const std::atomic<bool>* cancel = nullptr) override;
    Result Download(const GenericData::GDHttpRequest& request, const std::filesystem::path& file, GenericData::GDHttpProgress* progress = nullptr,
                    const std::atomic<bool>* cancel = nullptr) override;

private:
    struct RouteEntry
    {
        std::string contains;
        std::vector<Result> results;
        std::size_t next = 0;
    };

    mutable std::mutex m_mutex;
    std::vector<RouteEntry> m_routes;
    std::vector<std::string> m_urls;
    std::vector<std::string> m_agents;
    std::mutex m_holdMutex;
    std::condition_variable m_holdChanged;
    bool m_hold = false;
    mutable std::atomic<int> m_inFlight{0};
    mutable std::atomic<int> m_maxInFlight{0};
    std::vector<std::uint64_t> m_limits;
    std::atomic<bool> m_failAll{false};
    std::size_t m_cancelAfter = 0;
    std::atomic<bool>* m_cancelFlag = nullptr;
    std::uint64_t m_cancelDownloadAt = 0;
    std::atomic<bool>* m_cancelDownloadFlag = nullptr;
};

} // namespace RetroManagerTests
