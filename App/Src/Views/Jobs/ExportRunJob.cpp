#include "Views/Jobs/ExportRunJob.h"

#include <format>

#include "Application/GDEApplication.h"
#include "Browser/BrowserFormat.h"
#include "Export/ExportService.h"

namespace RetroManager
{

using namespace GenericData;

ExportRunJob::ExportRunJob(GDEApplication& application, std::shared_ptr<const ExportRunPlan> plan, ExportOptions options, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_plan(std::move(plan)), m_options(options)
{
}

ExportRunJob::~ExportRunJob()
{
    DestroyRunner();
}

void ExportRunJob::StartRunner()
{
    m_pool = std::make_unique<GDWorkerPool>(m_application.MainQueue(), ExportService::WorkerCount);
    m_executor = std::make_unique<ExportExecutor>(*m_pool, m_plan, m_options);
    m_executor->ProgressChanged.Connect(this, &ExportRunJob::OnExecutorProgress);
    m_executor->Finished.Connect(this, &ExportRunJob::OnExecutorFinished);
    ImportProgress progress;
    progress.label = std::format("Copying {} file(s) ({})", m_plan->FilesToCopy(), BrowserFormat::Size(m_plan->bytesToCopy));
    OnProgress(progress);
    m_executor->Start();
}

void ExportRunJob::Cancel()
{
    // The job ends when the executor has finished (it then delivers the result of the cancelled export): the dialog shows "Cancelling...".
    if (m_executor != nullptr && !IsFinished())
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void ExportRunJob::CancelRunner()
{
    if (m_executor != nullptr)
        m_executor->Cancel();
}

void ExportRunJob::DestroyRunner()
{
    m_executor.reset();
    m_pool.reset();
}

std::string ExportRunJob::CancelledText() const
{
    return "cancelled; the files copied so far stay, nothing is removed and no game list is written";
}

void ExportRunJob::OnExecutorProgress(const ExportProgress& progress)
{
    ImportProgress shown;
    if (progress.phase == ExportProgress::Phase::Copying)
    {
        shown.label = std::format("Copying file {} of {} ({} of {}): {}", progress.filesDone, progress.filesTotal, BrowserFormat::Size(progress.bytesDone),
                                  BrowserFormat::Size(progress.bytesTotal), progress.lastPath);
        shown.done = static_cast<std::size_t>(progress.bytesTotal != 0 ? progress.bytesDone / 1024 : progress.filesDone);
        shown.total = static_cast<std::size_t>(progress.bytesTotal != 0 ? progress.bytesTotal / 1024 : progress.filesTotal);
    }
    else
    {
        shown.label = "Removing files no longer wanted, writing game lists and the manifest";
    }
    OnProgress(shown);
}

void ExportRunJob::OnExecutorFinished(const ExportRunResult& result)
{
    m_result = result;
    m_hasResult = true;
    MarkFinished();
}

} // namespace RetroManager
