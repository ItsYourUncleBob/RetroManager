#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "Export/ExportRunPlan.h"
#include "Export/ExportSnapshot.h"
#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// The plan of an export (ExportPlanTask: manifest, sources, BIOS files, destination listing) as a job under the progress dialog. Writes
// nothing. Cancel stops the reading of the sources; the job then has no plan. Main thread only.
class ExportPlanJob : public RetroRunnerJob
{
public:
    ExportPlanJob(GenericData::GDEApplication& application, std::shared_ptr<const ExportSnapshot> snapshot, std::string command);
    ~ExportPlanJob() override;

    // The plan, once the job finished without being cancelled and made one; null when it could not (see Error).
    const std::shared_ptr<const ExportRunPlan>& Plan() const { return m_plan; }
    // Why there is no plan (empty when there is one).
    const std::string& Error() const { return m_error; }
    const ExportSnapshot& Snapshot() const { return *m_snapshot; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<const ExportSnapshot> m_snapshot;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    std::shared_ptr<const ExportRunPlan> m_plan;
    std::string m_error;
};

} // namespace RetroManager
