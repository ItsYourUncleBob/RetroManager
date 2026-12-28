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

TestScrapeHttp::Result TestScrapeHttp::Download(const GDHttpRequest&, const std::filesystem::path&, GenericData::GDHttpProgress*, const std::atomic<bool>*)
{
    return std::unexpected(Error("the scrape never uses Download"));
}

} // namespace RetroManagerTests
