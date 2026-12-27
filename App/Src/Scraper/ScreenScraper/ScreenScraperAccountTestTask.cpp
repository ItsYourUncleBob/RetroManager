#include "Scraper/ScreenScraper/ScreenScraperAccountTestTask.h"

#include "Scraper/ScreenScraper/ScreenScraperAccount.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"

namespace RetroManager
{

void ScreenScraperAccountTestTask::Run()
{
    if (m_devId.empty() || m_devPassword.empty())
    {
        m_failure = "this build has no ScreenScraper developer credentials, so ScreenScraper cannot be asked";
        return;
    }
    const ScreenScraperClient client(*m_http, ScreenScraperAccount::MakeCredentials(m_login, m_devId, m_devPassword));
    const auto info = ScreenScraperAccount::Test(client, m_cancel.get());
    if (info)
    {
        m_info = *info;
        m_succeeded = true;
        return;
    }
    // The failure's own text never holds a credential or a URL query (ScreenScraperFailure); an empty one is described by its kind.
    m_failure = info.error().text.empty() ? std::string(ScreenScraperErrors::Describe(info.error().error)) : info.error().text;
}

} // namespace RetroManager