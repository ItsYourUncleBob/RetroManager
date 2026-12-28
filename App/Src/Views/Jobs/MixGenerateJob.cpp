#include "Views/Jobs/MixGenerateJob.h"

#include <algorithm>
#include <format>

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Imaging/MixGenerateTask.h"

namespace RetroManager
{

using namespace GenericData;

MixGenerateJob::MixGenerateJob(GDEApplication& application, std::shared_ptr<const MixGenerateSnapshot> snapshot, std::string command)
    : RetroRunnerJob(std::move(command)),
      m_application(application),
      m_snapshot(std::move(snapshot)),
      m_progress(std::make_shared<MixGenerateProgress>()),
      m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

MixGenerateJob::~MixGenerateJob()
{
    DestroyRunner();
}

void MixGenerateJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &MixGenerateJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<MixGenerateTask>(m_snapshot, m_progress, m_cancel), &m_group);
}

std::string MixGenerateJob::Label() const
{
    if (*m_cancel)
        return "Cancelling...";
    const std::size_t total = m_progress->total.load();
    if (total == 0)
        return "Generating mix images...";
    return std::format("Generating mix images: {} of {}", std::min(m_progress->done.load(), total), total);
}

float MixGenerateJob::Progress() const
{
    const std::size_t total = m_progress->total.load();
    return total == 0 ? -1.0f : static_cast<float>(std::min(m_progress->done.load(), total)) / static_cast<float>(total);
}

void MixGenerateJob::Cancel()
{
    // The job ends when the task has been delivered (the report then says what was not looked at).
    if (!IsFinished() && !m_group.IsCancelled() && m_group.OutstandingCount() != 0)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void MixGenerateJob::CancelRunner()
{
    *m_cancel = true;
}

void MixGenerateJob::DestroyRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

std::string MixGenerateJob::CancelledText() const
{
    return "cancelled; the pictures made so far stay";
}

void MixGenerateJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& generate = static_cast<MixGenerateTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded)
    {
        m_report = generate.Report();
        m_hasReport = true;
    }
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the run failed: " + task.FailureMessage();
    else
        m_error = "the run was cancelled before it started";
    MarkFinished();
}

} // namespace RetroManager
