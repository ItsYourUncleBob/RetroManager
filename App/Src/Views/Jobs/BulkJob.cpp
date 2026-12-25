#include "Views/Jobs/BulkJob.h"

#include "Application/GDEApplication.h"
#include "Log.h"

namespace RetroManager
{

using namespace GenericData;

BulkJob::BulkJob(GDEApplication& application, GDDocument& document, GDCommandStack& stack, BulkPlan plan, std::string command)
    : RetroRunnerJob(std::move(command)), m_application(application), m_document(document), m_stack(stack), m_plan(std::move(plan))
{
}

BulkJob::~BulkJob()
{
    DestroyRunner();
}

void BulkJob::StartRunner()
{
    m_runner = std::make_unique<BulkRunner>(m_application.MainQueue(), m_document, m_stack, std::move(m_plan));
    m_runner->ProgressChanged.Connect(static_cast<RetroRunnerJob*>(this), &BulkJob::OnProgress);
    m_runner->Finished.Connect(this, &BulkJob::OnRunnerFinished);
    m_runner->Start();
}

void BulkJob::CancelRunner()
{
    if (m_runner != nullptr)
        m_runner->Cancel();
}

void BulkJob::DestroyRunner()
{
    m_runner.reset();
}

void BulkJob::OnRunnerFinished(const BulkResult& result)
{
    m_result = result;
    MarkFinished();
}

} // namespace RetroManager
