#include "Views/Jobs/ListFilterJob.h"

#include "Application/GDEApplication.h"
#include "Log.h"
#include "Views/Jobs/RetroJobLog.h"

namespace RetroManager
{

using namespace GenericData;

ListFilterJob::ListFilterJob(GDEApplication& application, GDDocument& document, GDCommandStack& stack, ListFilterRequest request, const RetroSystemTable& table,
                             std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table)
{
}

ListFilterJob::~ListFilterJob()
{
    DestroyRunner();
}

void ListFilterJob::StartRunner()
{
    m_runner = std::make_unique<ListFilterRunner>(m_application.Workers(), m_application.MainQueue(), m_document, m_stack, m_request, m_table);
    m_runner->SetUseLaunchBox(m_useLaunchBox);
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &ListFilterJob::OnProgress);
    m_runner->Finished.Connect(this, &ListFilterJob::OnRunnerFinished);
    m_runner->Start();
}

void ListFilterJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void ListFilterJob::DestroyRunner()
{
    m_runner.reset();
}

void ListFilterJob::OnRunnerFinished(const ListFilterResult& result)
{
    m_result = result;
    if (result.failed)
        Log::Error() << result.SummaryText();
    else if (!result.cancelled)
        RetroJobLog::WriteSummary(result.SummaryText());
    MarkFinished();
}

} // namespace RetroManager
