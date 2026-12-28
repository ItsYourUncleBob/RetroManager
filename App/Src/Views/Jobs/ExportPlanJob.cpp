#include "Views/Jobs/ExportPlanJob.h"

#include "Application/GDEApplication.h"
#include "Export/ExportPlanTask.h"
#include "Export/ExportSnapshotBuilder.h"
#include "GDWorkerPool.h"
#include "Systems/RetroSystemTableService.h"

namespace RetroManager
{

using namespace GenericData;

ExportPlanJob::ExportPlanJob(GDEApplication& application, const GDDocument& document, ExportRequest request, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_request(request), m_cancel(std::make_shared<std::atomic<bool>>(false))
{
    // What the progress dialog shows from the start.
    ImportProgress progress;
    progress.label = ReadingProjectLabel;
    OnProgress(progress);
}

ExportPlanJob::~ExportPlanJob()
{
    DestroyRunner();
}

GDEJobStep ExportPlanJob::Step(std::chrono::milliseconds budget)
{
    if (m_snapshot == nullptr && !IsFinished())
    {
        // The first step does nothing but let the dialog be painted with its label; the model is read in the next one.
        if (!m_announced)
        {
            m_announced = true;
            return GDEJobStep::Waiting;
        }
        auto snapshot = ExportSnapshotBuilder::Build(m_document, m_request, RetroSystemTableService::Table());
        if (!snapshot)
        {
            m_error = snapshot.error().ToString();
            MarkFinished();
            return GDEJobStep::Done;
        }
        m_snapshot = std::make_shared<const ExportSnapshot>(std::move(*snapshot));
    }
    return RetroRunnerJob::Step(budget);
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
