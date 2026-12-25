#pragma once

#include <memory>

#include "Curation/ListFilterRunner.h"
#include "Curation/ListFilterTypes.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Filter By List File (ListFilterRunner) as a job of the status bar; see ImportJob.
class ListFilterJob : public RetroRunnerJob
{
public:
    ListFilterJob(GenericData::GDEApplication& application, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, ListFilterRequest request,
                  const RetroSystemTable& table, std::string command);
    ~ListFilterJob() override;

    const ListFilterResult& Result() const { return m_result; }
    // False: match by title only, even when LaunchBox data is there (tests).
    void SetUseLaunchBox(bool use) { m_useLaunchBox = use; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;

private:
    void OnRunnerFinished(const ListFilterResult& result);

    GenericData::GDEApplication& m_application;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ListFilterRequest m_request;
    const RetroSystemTable& m_table;
    std::unique_ptr<ListFilterRunner> m_runner;
    ListFilterResult m_result;
    bool m_useLaunchBox = true;
};

} // namespace RetroManager
