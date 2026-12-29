#include "Scraper/Metadata/MetadataRunTask.h"

namespace RetroManager
{

MetadataRunTask::MetadataRunTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const MetadataSnapshot> snapshot, MetadataRunOptions options,
                                 std::shared_ptr<MetadataProgress> progress, std::shared_ptr<std::atomic<bool>> cancel)
    : m_services(std::move(services)), m_snapshot(std::move(snapshot)), m_options(options), m_progress(std::move(progress)), m_cancel(std::move(cancel))
{
}

void MetadataRunTask::Run()
{
    m_services->ConnectScreenScraper(m_cancel.get());
    ScrapeScreenScraperStatus status;
    status.enabled = m_services->ScreenScraperOn();
    if (status.enabled)
    {
        status.maxThreads = m_services->UserInfo().maxThreads;
        status.requestsPerMinute = m_services->UserInfo().requestsPerMinute;
        status.dailyRemaining = m_services->UserInfo().maxRequestsPerDay > 0 ? m_services->UserInfo().maxRequestsPerDay - m_services->UserInfo().requestsToday : -1;
    }
    m_progress->SetScreenScraper(status);

    MetadataRunInputs inputs;
    inputs.screenScraper = m_services->CacheFillInputs();
    inputs.launchBox = m_services->EngineInputs().launchBox;
    MetadataRunner runner(std::move(inputs), m_options);
    std::expected<MetadataRunResult, GenericData::Error> result = runner.Run(*m_snapshot, *m_cancel, m_progress.get());
    if (result)
    {
        std::vector<std::string> notes = m_services->Notes();
        notes.insert(notes.end(), result->notes.begin(), result->notes.end());
        result->notes = std::move(notes);
    }
    m_result = std::move(result);
}

} // namespace RetroManager
