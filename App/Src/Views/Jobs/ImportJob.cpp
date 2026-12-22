#include "Views/Jobs/ImportJob.h"

#include "Application/GDEApplication.h"
#include "Views/Jobs/RetroJobLog.h"

namespace RetroManager
{

using namespace GenericData;

ImportJob::ImportJob(GDEApplication& application, GDDocument& document, GDCommandStack& stack, ImportRequest request, const RetroSystemTable& table,
                     std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table)
{
}

ImportJob::~ImportJob()
{
    DestroyRunner();
}

void ImportJob::StartRunner()
{
    m_runner = std::make_unique<ImportRunner>(m_application.Workers(), m_application.MainQueue(), m_document, m_stack, m_request, m_table);
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &ImportJob::OnProgress);
    m_runner->Finished.Connect(this, &ImportJob::OnRunnerFinished);
    m_runner->Start();
}

void ImportJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void ImportJob::DestroyRunner()
{
    m_runner.reset();
}

void ImportJob::OnRunnerFinished(const ImportResult& result)
{
    m_result = result;
    if (!result.cancelled)
        RetroJobLog::WriteSummary(result.SummaryText());
    MarkFinished();
}

} // namespace RetroManager
