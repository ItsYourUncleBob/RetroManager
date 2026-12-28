#include "Views/Jobs/ScrapeRunJob.h"

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/ScrapeRunTask.h"

namespace RetroManager
{

using namespace GenericData;

ScrapeRunJob::ScrapeRunJob(GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const ScrapeSnapshot> snapshot,
                           ScrapeEngineOptions options, std::string command, ScrapeRunTask::Kind kind)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_services(std::move(services)),
      m_snapshot(std::move(snapshot)),
      m_options(options),
      m_kind(kind),
      m_progress(std::make_shared<ScrapeProgressState>()),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

ScrapeRunJob::~ScrapeRunJob()
{
    DestroyRunner();
}

void ScrapeRunJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &ScrapeRunJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<ScrapeRunTask>(m_services, m_snapshot, m_options, m_progress, m_cancel, m_kind), &m_group);
}

std::string ScrapeRunJob::Label() const
{
    return ScrapeProgressText::Scrape(m_progress->Get());
}

float ScrapeRunJob::Progress() const
{
    return ScrapeProgressText::ScrapeFraction(m_progress->Get());
}

void ScrapeRunJob::Cancel()
{
    // The job ends when the task has been delivered (it then hands over the results so far): the dialog shows "Cancelling...".
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void ScrapeRunJob::CancelRunner()
{
    *m_cancel = true;
}

void ScrapeRunJob::DestroyRunner()
{
    // The task may still be running (it stops at its next check and its result is dropped).
    *m_cancel = true;
    m_group.Cancel();
}

std::string ScrapeRunJob::CancelledText() const
{
    return "cancelled; the images found so far are in the cache and are added to the project";
}

void ScrapeRunJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& runTask = static_cast<ScrapeRunTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && runTask.Result().has_value())
    {
        m_result = *runTask.Result();
        m_hasResult = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = runTask.Result().error().ToString();
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the scrape failed: " + task.FailureMessage();
    else
        m_error = "the scrape was cancelled before it started";
    MarkFinished();
}

} // namespace RetroManager