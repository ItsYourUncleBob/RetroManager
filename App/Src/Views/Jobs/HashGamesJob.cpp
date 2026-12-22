#include "Views/Jobs/HashGamesJob.h"

#include "Application/GDEApplication.h"
#include "Views/Jobs/RetroJobLog.h"

namespace RetroManager
{

using namespace GenericData;

HashGamesJob::HashGamesJob(GDEApplication& application, GDDocument& document, GDCommandStack& stack, HashGamesRequest request, const RetroSystemTable& table,
                           std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table)
{
}

HashGamesJob::~HashGamesJob()
{
    DestroyRunner();
}

void HashGamesJob::StartRunner()
{
    m_runner = std::make_unique<HashGamesRunner>(m_application.Workers(), m_document, m_stack, m_request, m_table);
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &HashGamesJob::OnProgress);
    m_runner->Finished.Connect(this, &HashGamesJob::OnRunnerFinished);
    m_runner->Start();
}

void HashGamesJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void HashGamesJob::DestroyRunner()
{
    m_runner.reset();
}

void HashGamesJob::OnRunnerFinished(const HashGamesResult& result)
{
    m_result = result;
    if (!result.cancelled)
        RetroJobLog::WriteSummary(result.SummaryText());
    MarkFinished();
}

} // namespace RetroManager
