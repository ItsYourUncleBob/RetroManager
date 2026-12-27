#include "Views/Jobs/ScreenScraperCacheFillJob.h"

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/ScreenScraperCacheFillTask.h"

namespace RetroManager
{

using namespace GenericData;

ScreenScraperCacheFillJob::ScreenScraperCacheFillJob(GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot,
                                                     ScreenScraperCacheFillOptions options, std::string command)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_services(std::move(services)),
      m_snapshot(std::move(snapshot)),
      m_options(options),
      m_progress(std::make_shared<ScrapeProgressState>()),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

ScreenScraperCacheFillJob::~ScreenScraperCacheFillJob()
{
    DestroyRunner();
}

void ScreenScraperCacheFillJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &ScreenScraperCacheFillJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<ScreenScraperCacheFillTask>(m_services, m_snapshot, m_options, m_progress, m_cancel), &m_group);
}

std::string ScreenScraperCacheFillJob::Label() const
{
    return ScrapeProgressText::Fill(m_progress->Get());
}

float ScreenScraperCacheFillJob::Progress() const
{
    return ScrapeProgressText::FillFraction(m_progress->Get());
}

void ScreenScraperCacheFillJob::Cancel()
{
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void ScreenScraperCacheFillJob::CancelRunner()
{
    *m_cancel = true;
}

void ScreenScraperCacheFillJob::DestroyRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

std::string ScreenScraperCacheFillJob::CancelledText() const
{
    return "cancelled; what ScreenScraper answered so far is kept and is not asked again";
}

void ScreenScraperCacheFillJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& fillTask = static_cast<ScreenScraperCacheFillTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && fillTask.Result().has_value())
    {
        m_result = *fillTask.Result();
        m_hasResult = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = fillTask.Result().error().ToString();
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the cache fill failed: " + task.FailureMessage();
    else
        m_error = "the cache fill was cancelled before it started";
    MarkFinished();
}

} // namespace RetroManager