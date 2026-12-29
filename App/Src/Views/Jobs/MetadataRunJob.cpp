#include "Views/Jobs/MetadataRunJob.h"

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Scraper/Metadata/MetadataProgressText.h"
#include "Scraper/Metadata/MetadataRunTask.h"

namespace RetroManager
{

using namespace GenericData;

MetadataRunJob::MetadataRunJob(GDEApplication& application, std::shared_ptr<ScrapeServices> services, std::shared_ptr<const MetadataSnapshot> snapshot, MetadataRunOptions options,
                               std::string command)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_services(std::move(services)),
      m_snapshot(std::move(snapshot)),
      m_options(options),
      m_progress(std::make_shared<MetadataProgress>()),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

MetadataRunJob::~MetadataRunJob()
{
    DestroyRunner();
}

void MetadataRunJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &MetadataRunJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<MetadataRunTask>(m_services, m_snapshot, m_options, m_progress, m_cancel), &m_group);
}

std::string MetadataRunJob::Label() const
{
    return MetadataProgressText::Label(m_progress->Get());
}

float MetadataRunJob::Progress() const
{
    return MetadataProgressText::Fraction(m_progress->Get());
}

void MetadataRunJob::Cancel()
{
    // The job ends when the task has been delivered (it then hands over the games looked at so far): the dialog shows "Cancelling...".
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void MetadataRunJob::CancelRunner()
{
    *m_cancel = true;
}

void MetadataRunJob::DestroyRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

std::string MetadataRunJob::CancelledText() const
{
    return "cancelled; the text found so far is applied and what ScreenScraper answered is kept";
}

void MetadataRunJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& runTask = static_cast<MetadataRunTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && runTask.Result().has_value())
    {
        m_result = *runTask.Result();
        m_hasResult = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = runTask.Result().error().ToString();
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "Scrape Metadata failed: " + task.FailureMessage();
    else
        m_error = "Scrape Metadata was cancelled before it started";
    MarkFinished();
}

} // namespace RetroManager
