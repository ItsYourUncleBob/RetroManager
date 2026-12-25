#include "Views/Jobs/IdentifyGamesJob.h"

#include "Application/GDEApplication.h"
#include "Views/Jobs/RetroJobLog.h"

namespace RetroManager
{

using namespace GenericData;

IdentifyGamesJob::IdentifyGamesJob(GDEApplication& application, GDDocument& document, GDCommandStack& stack, IdentifyRequest request, const RetroSystemTable& table,
                               std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table)
{
}

IdentifyGamesJob::~IdentifyGamesJob()
{
    DestroyRunner();
}

void IdentifyGamesJob::StartRunner()
{
    m_runner = std::make_unique<IdentifyRunner>(m_application.Workers(), m_application.MainQueue(), m_document, m_stack, m_request, m_table);
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &IdentifyGamesJob::OnProgress);
    m_runner->Finished.Connect(this, &IdentifyGamesJob::OnRunnerFinished);
    m_runner->Start();
}

void IdentifyGamesJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void IdentifyGamesJob::DestroyRunner()
{
    m_runner.reset();
}

void IdentifyGamesJob::OnRunnerFinished(const IdentifyResult& result)
{
    m_result = result;
    if (!result.cancelled)
        RetroJobLog::WriteSummary(result.SummaryText());
    MarkFinished();
}

} // namespace RetroManager
