#pragma once

#include <memory>

#include "Curation/BulkPlan.h"
#include "Curation/BulkResult.h"
#include "Curation/BulkRunner.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// A bulk curation command (BulkRunner) as a job under the progress dialog; see ImportJob. Used for the plans too big to apply without a
// pause (RetroBulkCommands::DefaultSynchronousLimit).
class BulkJob : public RetroRunnerJob
{
public:
    BulkJob(GenericData::GDEApplication& application, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, BulkPlan plan, std::string command);
    ~BulkJob() override;

    const BulkResult& Result() const { return m_result; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;

private:
    void OnRunnerFinished(const BulkResult& result);

    GenericData::GDEApplication& m_application;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    BulkPlan m_plan;
    std::unique_ptr<BulkRunner> m_runner;
    BulkResult m_result;
};

} // namespace RetroManager
