#pragma once

#include <memory>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Identify/IdentifyRunner.h"
#include "Identify/IdentifyTypes.h"
#include "Systems/RetroSystemTable.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Identify Games (IdentifyRunner) as a job of the status bar; see ImportJob.
class IdentifyGamesJob : public RetroRunnerJob
{
public:
    IdentifyGamesJob(GenericData::GDEApplication& application, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, IdentifyRequest request,
                     const RetroSystemTable& table, std::string command);
    ~IdentifyGamesJob() override;

    const IdentifyResult& Result() const { return m_result; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;

private:
    void OnRunnerFinished(const IdentifyResult& result);

    GenericData::GDEApplication& m_application;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    IdentifyRequest m_request;
    const RetroSystemTable& m_table;
    std::unique_ptr<IdentifyRunner> m_runner;
    IdentifyResult m_result;
};

} // namespace RetroManager
