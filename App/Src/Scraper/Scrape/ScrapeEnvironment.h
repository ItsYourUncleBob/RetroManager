#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "GDHttpClient.h"
#include "GDLoginStore.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/ScreenScraper/ScreenScraperClock.h"

namespace RetroManager
{

// What the scraping commands reach the outside world through: the HTTP client, the store of the ScreenScraper login, the clock of the
// request throttle, and the numbers of a run. The program uses Real(); the tests give a fake client, a fake login store and a fake clock, so that
// no test touches the network or the Windows Credential Manager. Shared pointers because the jobs outlive the call that made them.
struct ScrapeEnvironment
{
    std::shared_ptr<GenericData::GDHttpClient> http;
    std::shared_ptr<GenericData::GDLoginStore> loginStore;
    std::shared_ptr<ScreenScraperClock> clock;
    // Tests: the developer id and password to use instead of the ones built into the program.
    std::optional<std::pair<std::string, std::string>> developerCredentials;
    // The threads and waits of a run (the defaults are the old tool's; tests turn the waits down).
    ScrapeEngineOptions engine;

    // The real thing: WinHTTP, the Windows Credential Manager (the login of the old tool is found under the same name) and the real time.
    // Making it opens an HTTP session and nothing else: no request, no credential is read.
    [[nodiscard]] static ScrapeEnvironment Real();

    // True when ScreenScraper can be asked at all: developer credentials are given or built into this program.
    [[nodiscard]] bool DeveloperCredentialsAvailable() const;
    // The developer id and password to send ("" when there are none).
    [[nodiscard]] std::pair<std::string, std::string> DeveloperCredentials() const;
};

} // namespace RetroManager