#include "Scraper/Scrape/ScrapeEnvironment.h"

#include "GDWinHttpClient.h"
#include "GDWindowsLoginStore.h"
#include "Scraper/ScreenScraper/ScreenScraperDevCredentials.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemClock.h"

namespace RetroManager
{

ScrapeEnvironment ScrapeEnvironment::Real()
{
    ScrapeEnvironment environment;
    environment.http = std::make_shared<GenericData::GDWinHttpClient>();
    environment.loginStore = std::make_shared<GenericData::GDWindowsLoginStore>();
    environment.clock = std::make_shared<ScreenScraperSystemClock>();
    return environment;
}

bool ScrapeEnvironment::DeveloperCredentialsAvailable() const
{
    return developerCredentials.has_value() ? !developerCredentials->first.empty() && !developerCredentials->second.empty()
                                            : ScreenScraperDevCredentials::IsConfigured();
}

std::pair<std::string, std::string> ScrapeEnvironment::DeveloperCredentials() const
{
    if (developerCredentials.has_value())
        return *developerCredentials;
    return {ScreenScraperDevCredentials::DevId(), ScreenScraperDevCredentials::DevPassword()};
}

} // namespace RetroManager