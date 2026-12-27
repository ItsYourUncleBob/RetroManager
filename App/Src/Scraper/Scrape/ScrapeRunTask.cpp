#include "Scraper/Scrape/ScrapeRunTask.h"

namespace RetroManager
{

ScrapeRunTask::ScrapeRunTask(std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot, ScrapeEngineOptions options,
                             std::shared_ptr<ScrapeProgressState> progress, std::shared_ptr<std::atomic<bool>> cancel, Kind kind)
    : m_services(std::move(services)), m_snapshot(std::move(snapshot)), m_options(options), m_progress(std::move(progress)), m_cancel(std::move(cancel)), m_kind(kind)
{
}

void ScrapeRunTask::Run()
{
    m_services->ConnectScreenScraper(m_cancel.get());
    ScrapeEngine engine(m_services->EngineInputs(), m_options);
    std::expected<ScrapeRunResult, GenericData::Error> run = m_kind == Kind::Reevaluate    ? engine.RunReevaluate(*m_snapshot, *m_cancel, m_progress.get())
        : m_kind == Kind::Alternatives ? engine.RunAlternatives(*m_snapshot, *m_cancel, m_progress.get())
                                       : engine.Run(*m_snapshot, *m_cancel, m_progress.get());
    if (run)
    {
        std::vector<std::string> notes = m_services->Notes();
        notes.insert(notes.end(), m_snapshot->notes.begin(), m_snapshot->notes.end());
        notes.insert(notes.end(), run->notes.begin(), run->notes.end());
        run->notes = std::move(notes);
    }
    m_result = std::move(run);
}

} // namespace RetroManager