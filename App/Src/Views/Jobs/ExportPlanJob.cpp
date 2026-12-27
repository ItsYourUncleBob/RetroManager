#include "Views/Jobs/ExportPlanJob.h"

#include "Application/GDEApplication.h"
#include "Export/ExportPlanTask.h"
#include "GDWorkerPool.h"

namespace RetroManager
{

using namespace GenericData;

ExportPlanJob::ExportPlanJob(GDEApplication& application, std::shared_ptr<const ExportSnapshot> snapshot, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_snapshot(std::move(snapshot)), m_cancel(std::make_shared<std::atomic<bool>>(false))
{
}

ExportPlanJob::~ExportPlanJob()
{
    DestroyRunner();
}

void ExportPlanJob::StartRunner()
{
    ImportProgress progress;
    progress.label = "Reading the sources and the destination";
    OnProgress(progress);
    m_group.TaskFinished.Connect(this, &ExportPlanJob::OnTaskFinished);
    m_application.Workers().Submit(std::make_unique<ExportPlanTask>(m_snapshot, std::vector<ExportWantedFile>(), m_cancel), &m_group);
}

void ExportPlanJob::CancelRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

void ExportPlanJob::DestroyRunner()
{
    *m_cancel = true;
    m_group.Cancel();
}

std::string ExportPlanJob::CancelledText() const
{
    return "cancelled; nothing was written";
}

void ExportPlanJob::OnTaskFinished(GDWorkerTask& task)
{
    auto& planTask = static_cast<ExportPlanTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && planTask.Plan().has_value())
        m_plan = std::make_shared<const ExportRunPlan>(std::move(*planTask.Plan()));
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_error = "the plan failed: " + task.FailureMessage();
    else if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_error = planTask.Plan().error().ToString();
    else
        m_error = "the plan was cancelled";
    MarkFinished();
}

} // namespace RetroManager
