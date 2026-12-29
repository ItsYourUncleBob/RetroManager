#pragma once

// A real editor (UiFixture) on a made-up scrape project (TestScrapeFixture: systems snes and nes, a scraper configuration, a scrape cache folder
// with made-up LaunchBox data) with the scraping commands wired to a fake HTTP client, a fake login store and a fake clock, so that no test
// touches the network or the Windows Credential Manager. Include after <doctest/doctest.h>.

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

#include "Application/GDEApplication.h"
#include "Application/GDEJobRunner.h"
#include "GDFakeLoginStore.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/Scrape/ScrapeEnvironment.h"
#include "Support/TestScrapeFixture.h"
#include "Support/TestScreenScraperAnswers.h"
#include "UiTestSupport.h"
#include "Views/RetroEditorExtensions.h"
#include "Views/RetroScrapeCommands.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManagerTests
{

// An HTTP client that passes everything on to another one, except the requests whose address contains `gated`: the first `passFirst` of them
// go through, the others wait (as a slow server does) until Release is called or the caller's cancel flag is set.
class UiGatedHttp : public GenericData::GDHttpClient
{
public:
    explicit UiGatedHttp(GenericData::GDHttpClient& inner) : m_inner(inner) {}
    ~UiGatedHttp() override { Release(); }

    void Gate(std::string gated, int passFirst)
    {
        m_gated = std::move(gated);
        m_pass = passFirst;
    }
    void Release() { m_released = true; }
    int Waiting() const { return m_waiting; }

    std::expected<GenericData::GDHttpResponse, GenericData::Error> Send(const GenericData::GDHttpRequest& request, const std::atomic<bool>* cancel = nullptr) override
    {
        if (!m_gated.empty() && request.url.find(m_gated) != std::string::npos && m_pass-- <= 0)
        {
            ++m_waiting;
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
            while (!m_released && std::chrono::steady_clock::now() < end)
            {
                if (cancel != nullptr && cancel->load())
                {
                    --m_waiting;
                    return std::unexpected(GenericData::Error("cancelled"));
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            --m_waiting;
        }
        return m_inner.Send(request, cancel);
    }
    std::expected<GenericData::GDHttpResponse, GenericData::Error> Download(const GenericData::GDHttpRequest& request, const std::filesystem::path& file,
                                                                            GenericData::GDHttpProgress* progress = nullptr, const std::atomic<bool>* cancel = nullptr) override
    {
        return m_inner.Download(request, file, progress, cancel);
    }

private:
    GenericData::GDHttpClient& m_inner;
    std::string m_gated;
    std::atomic<int> m_pass{0};
    std::atomic<int> m_waiting{0};
    std::atomic<bool> m_released{false};
};

// Declaration order matters: the made-up data first, the editor last-but-one.
struct UiScrapeFixture
{
    static constexpr std::chrono::seconds Timeout{60};

    TestScrapeFixture data;
    UiGatedHttp gated;
    UiFixture ui{true, false};
    RetroManager::RetroEditorExtensions* extensions = nullptr;
    std::shared_ptr<GenericData::GDFakeLoginStore> logins = std::make_shared<GenericData::GDFakeLoginStore>();

    // `routeScreenScraper` false leaves ScreenScraper without routes: a test adds its own answers, or none (ScreenScraper then cannot be used).
    explicit UiScrapeFixture(const std::string& name, bool routeScreenScraper = true) : data(name), gated(data.http)
    {
        data.UseLaunchBox();
        data.RouteLaunchBoxImages();
        if (routeScreenScraper)
            data.RouteScreenScraperAnswers();
    }

    ~UiScrapeFixture() { RetroManager::LaunchBoxImageIndexStore::Clear(); }

    // The environment the commands use: the gated fake client over the routes of `data`, the fake login store, the fake clock, made-up developer
    // credentials and an engine without waits.
    RetroManager::ScrapeEnvironment Environment(std::shared_ptr<GenericData::GDHttpClient> http = nullptr)
    {
        RetroManager::ScrapeEnvironment environment;
        environment.http = http != nullptr ? std::move(http) : std::shared_ptr<GenericData::GDHttpClient>(std::shared_ptr<void>(), &gated);
        environment.loginStore = logins;
        environment.clock = std::shared_ptr<RetroManager::ScreenScraperClock>(std::shared_ptr<void>(), &data.clock);
        environment.developerCredentials = std::make_pair(std::string(TestScreenScraperAnswers::DevId), std::string(TestScreenScraperAnswers::DevPassword));
        environment.engine = TestScrapeFixture::Options(2);
        return environment;
    }

    // Saves the made-up project and opens it in the editor with the made-up system table (snes: ScreenScraper 4, LaunchBox "Test Console").
    void Open(bool withCacheFolder = true)
    {
        if (!withCacheFolder)
            dynamic_cast<RetroManager::RetroProject*>(data.project.Document().Root())->SetScrapeCacheRoot("");
        data.project.Save();
        RetroManager::RetroSystemTableService::Set(data.table);
        extensions = &RetroManager::RetroEditorExtensions::Install(*ui.editor);
        extensions->Scrape().SetEnvironment(Environment());
        REQUIRE(ui.editor->Documents().Open(data.project.Root() / "Test.rmproj"));
        ui.document = ui.editor->Documents().Current();
        REQUIRE(ui.document != nullptr);
        ui.Settle();
    }

    RetroManager::RetroScrapeCommands& Scrape() { return extensions->Scrape(); }

    // Runs the loop until `runs` commands have run to their end and nothing runs or waits.
    bool WaitForRuns(std::size_t runs)
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        while (Scrape().RunCount() < runs || Scrape().IsBusy() || !ui.editor->Application().Jobs().IsIdle())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ui.Settle();
        ui.Settle();
        return true;
    }

    bool WaitUntilIdle()
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        while (Scrape().IsBusy() || !ui.editor->Application().Jobs().IsIdle())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ui.Settle();
        return true;
    }

    // Runs the loop until the condition holds, it is false after the time is up.
    template <class Condition>
    bool PumpUntil(Condition condition)
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    // The number of nodes of a class in the open project.
    template <class T>
    std::size_t CountNodes() const
    {
        std::size_t count = 0;
        Walk<T>(*ui.document->Root(), count);
        return count;
    }

private:
    template <class T>
    static void Walk(const GenericData::GDItem& item, std::size_t& count)
    {
        for (const auto& child : item.Children())
        {
            if (dynamic_cast<const T*>(child.get()) != nullptr)
                ++count;
            Walk<T>(*child, count);
        }
    }
};

} // namespace RetroManagerTests