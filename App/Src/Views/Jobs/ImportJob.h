#pragma once

#include <memory>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Import/ImportRequest.h"
#include "Import/ImportResult.h"
#include "Import/ImportRunner.h"
#include "Systems/RetroSystemTable.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// An import command (ImportRunner) as a job of the status bar: label and progress follow the runner, Cancel cancels it, and when it
// finishes the summary is written to the log and the problems are listed as warnings. The document, the command stack and the table
// must outlive the job (the controller abandons the job before a document closes).
class ImportJob : public RetroRunnerJob
{
public:
    ImportJob(GenericData::GDEApplication& application, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, ImportRequest request,
              const RetroSystemTable& table, std::string command);
    ~ImportJob() override;

    // After the service finished.
    const ImportResult& Result() const { return m_result; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;

private:
    void OnRunnerFinished(const ImportResult& result);

    GenericData::GDEApplication& m_application;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ImportRequest m_request;
    const RetroSystemTable& m_table;
    std::unique_ptr<ImportRunner> m_runner;
    ImportResult m_result;
};

} // namespace RetroManager
