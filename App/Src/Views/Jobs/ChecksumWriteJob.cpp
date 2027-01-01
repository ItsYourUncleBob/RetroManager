#include "Views/Jobs/ChecksumWriteJob.h"

#include "Application/GDEApplication.h"
#include "Views/Jobs/RetroJobLog.h"

namespace RetroManager
{

using namespace GenericData;

ChecksumWriteJob::ChecksumWriteJob(GDEApplication& application, std::shared_ptr<const ChecksumPlan> plan, std::set<std::string> systems,
                                   std::filesystem::path projectFolder, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_plan(std::move(plan)), m_systems(std::move(systems)),
      m_projectFolder(std::move(projectFolder))
{
}

ChecksumWriteJob::~ChecksumWriteJob()
{
    DestroyRunner();
}

void ChecksumWriteJob::StartRunner()
{
    m_runner = std::make_unique<SourceChecksumRunner>(m_application.Workers(), m_plan, m_systems, m_projectFolder);
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &ChecksumWriteJob::OnProgress);
    m_runner->Finished.Connect(this, &ChecksumWriteJob::OnRunnerFinished);
    m_runner->Start();
}

void ChecksumWriteJob::Cancel()
{
    if (!IsFinished() && m_runner != nullptr)
    {
        CancelRunner();
        LogCancelled();
        return;
    }
    RetroRunnerJob::Cancel();
}

void ChecksumWriteJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void ChecksumWriteJob::DestroyRunner()
{
    m_runner.reset();
}

std::string ChecksumWriteJob::CancelledText() const
{
    return "cancelled; the lists already written stay";
}

void ChecksumWriteJob::OnRunnerFinished(const ChecksumResult& result)
{
    m_result = result;
    RetroJobLog::WriteSummary(result.SummaryText());
    MarkFinished();
}

} // namespace RetroManager
