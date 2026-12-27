#pragma once

#include <memory>
#include <string>

#include "Export/ExportExecutor.h"
#include "Export/ExportOptions.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRunResult.h"
#include "GDWorkerPool.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Runs an ExportRunPlan (ExportExecutor, on a pool of ExportService::WorkerCount threads of its own) under the progress dialog: files and
// bytes done, the file last finished, and Cancel. Cancel stops the copies at the next block of each file; the job (and its dialog) ends
// when the executor has finished, which is what delivers the result of a cancelled export (the files copied so far are in the manifest).
// Main thread only.
class ExportRunJob : public RetroRunnerJob
{
public:
    ExportRunJob(GenericData::GDEApplication& application, std::shared_ptr<const ExportRunPlan> plan, ExportOptions options, std::string command);
    ~ExportRunJob() override;

    // What the export did; valid once the job finished (also for a cancelled or failed export).
    const ExportRunResult& Result() const { return m_result; }
    // False when the job ended without the executor having finished (the project was closed, or Cancel before it started).
    bool HasResult() const { return m_hasResult; }
    const ExportRunPlan& Plan() const { return *m_plan; }

    void Cancel() override;

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnExecutorProgress(const ExportProgress& progress);
    void OnExecutorFinished(const ExportRunResult& result);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<const ExportRunPlan> m_plan;
    ExportOptions m_options;
    std::unique_ptr<GenericData::GDWorkerPool> m_pool;
    std::unique_ptr<ExportExecutor> m_executor;
    ExportRunResult m_result;
    bool m_hasResult = false;
};

} // namespace RetroManager
