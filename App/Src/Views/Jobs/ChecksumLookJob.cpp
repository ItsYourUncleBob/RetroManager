#include "Views/Jobs/ChecksumLookJob.h"

#include "Application/GDEApplication.h"
#include "GDWorkerPool.h"
#include "Hashing/ChecksumLookTask.h"

namespace RetroManager
{

using namespace GenericData;

ChecksumLookJob::ChecksumLookJob(GDEApplication& application, ImportSourceInfo source, std::set<std::string> arcade, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_source(std::move(source)), m_arcade(std::move(arcade))
{
}

ChecksumLookJob::~ChecksumLookJob()
{
    DestroyRunner();
}

void ChecksumLookJob::StartRunner()
{
    m_group.TaskFinished.Connect(this, &ChecksumLookJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<ChecksumLookTask>(m_source, m_arcade), &m_group);
}

void ChecksumLookJob::CancelRunner()
{
    m_group.Cancel();
}

void ChecksumLookJob::DestroyRunner()
{
    m_group.Cancel();
}

std::string ChecksumLookJob::CancelledText() const
{
    return "cancelled; nothing was written";
}

void ChecksumLookJob::OnTaskFinished(GDWorkerTask& task)
{
    auto plan = std::make_shared<ChecksumPlan>(std::move(static_cast<ChecksumLookTask&>(task).Plan()));
    if (task.GetState() == GDWorkerTask::State::Failed)
        plan->error = "reading the game lists failed: " + task.FailureMessage();
    m_plan = std::move(plan);
    MarkFinished();
}

} // namespace RetroManager
