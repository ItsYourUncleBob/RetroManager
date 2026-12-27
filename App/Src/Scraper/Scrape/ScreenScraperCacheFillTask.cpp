#include "Scraper/Scrape/ScreenScraperCacheFillTask.h"

namespace RetroManager
{

ScreenScraperCacheFillTask::ScreenScraperCacheFillTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot,
                                                       ScreenScraperCacheFillOptions options, std::shared_ptr<ScrapeProgressState> progress,
                                                       std::shared_ptr<std::atomic<bool>> cancel)
    : m_services(std::move(services)), m_snapshot(std::move(snapshot)), m_options(options), m_progress(std::move(progress)), m_cancel(std::move(cancel))
{
}

void ScreenScraperCacheFillTask::Run()
{
    m_services->ConnectScreenScraper(m_cancel.get());
    if (!m_services->ScreenScraperOn())
    {
        std::string why = "ScreenScraper is not set up";
        for (const std::string& note : m_services->Notes())
            if (note.starts_with("ScreenScraper") || note.starts_with("The stored ScreenScraper"))
                why = note;
        m_result = std::unexpected(GenericData::Error(why));
        return;
    }
    ScrapeScreenScraperStatus status;
    status.enabled = true;
    status.maxThreads = m_services->UserInfo().maxThreads;
    status.requestsPerMinute = m_services->UserInfo().requestsPerMinute;
    status.dailyRemaining = m_services->UserInfo().maxRequestsPerDay > 0 ? m_services->UserInfo().maxRequestsPerDay - m_services->UserInfo().requestsToday : -1;
    m_progress->SetScreenScraper(status);
    ScreenScraperCacheFill fill(m_services->CacheFillInputs(), m_options);
    std::expected<ScreenScraperCacheFillResult, GenericData::Error> result = fill.Run(*m_snapshot, *m_cancel, m_progress.get());
    if (result)
    {
        std::vector<std::string> notes = m_services->Notes();
        notes.insert(notes.end(), m_snapshot->notes.begin(), m_snapshot->notes.end());
        notes.insert(notes.end(), result->notes.begin(), result->notes.end());
        result->notes = std::move(notes);
    }
    m_result = std::move(result);
}

} // namespace RetroManager