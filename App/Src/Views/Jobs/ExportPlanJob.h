#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "Export/ExportRequest.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportSnapshot.h"
#include "GDDocument.h"
#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// The plan of an export as a job under the progress dialog. Writes nothing. Main thread only.
//
// Two phases. First the snapshot of the project (ExportSnapshotBuilder::Build), on the main thread because it reads the model: it takes about
// 0.7 s for 5,000 games with a mix in Release and several seconds in Debug. The job's first step only shows the label "Reading the project"
// and returns, so that the progress dialog is painted before the snapshot is built; the snapshot is built in the next step. Then the plan
// (ExportPlanTask: manifest, sources, BIOS files, destination listing) on a worker. Cancel stops the reading of the sources (a cancel that
// comes before the snapshot is built ends the job before it); the job then has no plan.
class ExportPlanJob : public RetroRunnerJob
{
public:
    // `document` must outlive the job (the job controller drops the job when the document closes).
    ExportPlanJob(GenericData::GDEApplication& application, const GenericData::GDDocument& document, ExportRequest request, std::string command);
    ~ExportPlanJob() override;

    // Announces the phase on the first step; builds the snapshot on the second; then behaves as the other runner jobs.
    GenericData::GDEJobStep Step(std::chrono::milliseconds budget) override;

    // The plan, once the job finished without being cancelled and made one; null when it could not (see Error).
    const std::shared_ptr<const ExportRunPlan>& Plan() const { return m_plan; }
    // Why there is no plan (empty when there is one).
    const std::string& Error() const { return m_error; }
    // The snapshot the plan was made from; null until it has been built (or when it could not be).
    const std::shared_ptr<const ExportSnapshot>& Snapshot() const { return m_snapshot; }
    // The label of the phase before the plan.
    static constexpr const char* ReadingProjectLabel = "Reading the project...";

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    const GenericData::GDDocument& m_document;
    ExportRequest m_request;
    // The first step has been taken (the label was shown).
    bool m_announced = false;
    std::shared_ptr<const ExportSnapshot> m_snapshot;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    std::shared_ptr<const ExportRunPlan> m_plan;
    std::string m_error;
};

} // namespace RetroManager
