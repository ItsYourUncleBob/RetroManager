#include "Support/TestScrapeHttp.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace RetroManagerTests
{

using GenericData::Error;
using GenericData::GDHttpRequest;
using GenericData::GDHttpResponse;

TestScrapeHttp::Result TestScrapeHttp::Answer(int status, std::string body)
{
    GDHttpResponse response;
    response.status = status;
    response.body = std::move(body);
    return response;
}

TestScrapeHttp::Result TestScrapeHttp::Fail(const std::string& message)
{
    return std::unexpected(Error(message));
}

void TestScrapeHttp::Route(std::string urlContains, Result result)
{
    std::vector<Result> results;
    results.push_back(std::move(result));
    RouteSequence(std::move(urlContains), std::move(results));
}

void TestScrapeHttp::RouteSequence(std::string urlContains, std::vector<Result> results)
{
    const std::scoped_lock lock(m_mutex);
    // A later route wins over an earlier one that matches the same address.
    m_routes.insert(m_routes.begin(), RouteEntry{std::move(urlContains), std::move(results), 0});
}

void TestScrapeHttp::CancelAfter(std::size_t count, std::atomic<bool>* flag)
{
    const std::scoped_lock lock(m_mutex);
    m_cancelAfter = count;
    m_cancelFlag = flag;
}

std::vector<std::string> TestScrapeHttp::Urls() const
{
    const std::scoped_lock lock(m_mutex);
    return m_urls;
}

std::size_t TestScrapeHttp::Total() const
{
    const std::scoped_lock lock(m_mutex);
    return m_urls.size();
}

std::size_t TestScrapeHttp::Count(std::string_view urlContains) const
{
    const std::scoped_lock lock(m_mutex);
    std::size_t count = 0;
    for (const std::string& url : m_urls)
        if (url.find(urlContains) != std::string::npos)
            ++count;
    return count;
}

int TestScrapeHttp::MaxConcurrent() const
{
    return m_maxInFlight.load();
}

std::size_t TestScrapeHttp::CountLimited() const
{
    const std::scoped_lock lock(m_mutex);
    std::size_t count = 0;
    for (const std::uint64_t limit : m_limits)
        if (limit != 0)
            ++count;
    return count;
}

std::uint64_t TestScrapeHttp::BiggestLimit() const
{
    const std::scoped_lock lock(m_mutex);
    std::uint64_t biggest = 0;
    for (const std::uint64_t limit : m_limits)
        biggest = std::max(biggest, limit);
    return biggest;
}

std::string TestScrapeHttp::WrongUserAgent(std::string_view expected) const
{
    const std::scoped_lock lock(m_mutex);
    for (const std::string& agent : m_agents)
        if (agent != expected)
            return agent;
    return {};
}

void TestScrapeHttp::Hold(bool hold)
{
    {
        const std::scoped_lock lock(m_holdMutex);
        m_hold = hold;
    }
    m_holdChanged.notify_all();
}

bool TestScrapeHttp::WaitForInFlight(int count, int milliseconds) const
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    while (m_inFlight.load() < count && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return m_inFlight.load() >= count;
}

void TestScrapeHttp::Clear()
{
    const std::scoped_lock lock(m_mutex);
    m_urls.clear();
    m_agents.clear();
    m_limits.clear();
    for (RouteEntry& route : m_routes)
        route.next = 0;
}

TestScrapeHttp::Result TestScrapeHttp::Send(const GDHttpRequest& request, const std::atomic<bool>* cancel)
{
    if (cancel != nullptr && cancel->load())
        return std::unexpected(GDHttpClient::CancelledError());
    Result result = std::unexpected(Error("no route for the request"));
    const int inFlight = ++m_inFlight;
    int seen = m_maxInFlight.load();
    while (inFlight > seen && !m_maxInFlight.compare_exchange_weak(seen, inFlight))
    {
    }
    struct Leave
    {
        std::atomic<int>& counter;
        ~Leave() { --counter; }
    } leave{m_inFlight};
    {
        std::unique_lock holdLock(m_holdMutex);
        while (m_hold)
            m_holdChanged.wait(holdLock);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    {
        const std::scoped_lock lock(m_mutex);
        m_urls.push_back(request.url);
        m_agents.push_back(request.userAgent);
        m_limits.push_back(request.maxBodyBytes);
        if (m_cancelFlag != nullptr && m_urls.size() >= m_cancelAfter)
            m_cancelFlag->store(true);
        if (m_failAll)
            return std::unexpected(Error("the network is off"));
        for (RouteEntry& route : m_routes)
        {
            if (request.url.find(route.contains) == std::string::npos || route.results.empty())
                continue;
            result = route.results[route.next];
            if (route.next + 1 < route.results.size())
                ++route.next;
            break;
        }
    }
    if (result && request.maxBodyBytes != 0 && result->body.size() > request.maxBodyBytes)
    {
        result->body.resize(static_cast<std::size_t>(request.maxBodyBytes));
        result->truncated = true;
    }
    return result;
}

void TestScrapeHttp::CancelDownloadAfterBytes(std::uint64_t bytes, std::atomic<bool>* flag)
{
    const std::scoped_lock lock(m_mutex);
    m_cancelDownloadAt = bytes;
    m_cancelDownloadFlag = flag;
}

// The answer is looked up like a Send's, then written to the file the way the real client does: in steps, to "<file>.part", renamed when whole; a cancel between
// steps, an error or a body over the limit leaves nothing. A non-2xx answer keeps its body in memory (it is an error text), nothing is written.
TestScrapeHttp::Result TestScrapeHttp::Download(const GDHttpRequest& request, const std::filesystem::path& file, GenericData::GDHttpProgress* progress,
                                                const std::atomic<bool>* cancel)
{
    GDHttpRequest unlimited = request;
    unlimited.maxBodyBytes = 0;
    Result result = Send(unlimited, cancel);
    if (!result)
        return result;
    GDHttpResponse& response = *result;
    if (response.status < 200 || response.status >= 300)
        return result;
    if (request.maxBodyBytes != 0 && response.body.size() > request.maxBodyBytes)
    {
        response.body.clear();
        response.truncated = true;
        return result;
    }
    auto target = GenericData::GDHttpDownloadFile::Create(file);
    if (!target)
        return std::unexpected(target.error());
    std::uint64_t cancelAt = 0;
    std::atomic<bool>* cancelFlag = nullptr;
    {
        const std::scoped_lock lock(m_mutex);
        cancelAt = m_cancelDownloadAt;
        cancelFlag = m_cancelDownloadFlag;
    }
    const std::uint64_t total = response.body.size();
    std::uint64_t written = 0;
    while (written < total)
    {
        if (cancel != nullptr && cancel->load())
            return std::unexpected(GDHttpClient::CancelledError());
        const std::size_t step = static_cast<std::size_t>(std::min<std::uint64_t>(DownloadChunk, total - written));
        if (auto wrote = (*target)->Write(response.body.data() + written, step); !wrote)
            return std::unexpected(wrote.error());
        written += step;
        if (progress != nullptr && progress->listener != nullptr)
            progress->listener->OnProgress(written, total);
        if (cancelFlag != nullptr && cancelAt != 0 && written >= cancelAt)
            cancelFlag->store(true);
    }
    if (auto committed = (*target)->Commit(); !committed)
        return std::unexpected(committed.error());
    response.body.clear();
    return result;
}

} // namespace RetroManagerTests
