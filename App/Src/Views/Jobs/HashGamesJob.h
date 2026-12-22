#pragma once

#include <memory>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Hashing/HashGamesRunner.h"
#include "Hashing/HashGamesTypes.h"
#include "Systems/RetroSystemTable.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// Hash Games (HashGamesRunner) as a job of the status bar; see ImportJob.
class HashGamesJob : public RetroRunnerJob
{
public:
    HashGamesJob(GenericData::GDEApplication& application, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, HashGamesRequest request,
                 const RetroSystemTable& table, std::string command);
    ~HashGamesJob() override;

    const HashGamesResult& Result() const { return m_result; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;

private:
    void OnRunnerFinished(const HashGamesResult& result);

    GenericData::GDEApplication& m_application;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    HashGamesRequest m_request;
    const RetroSystemTable& m_table;
    std::unique_ptr<HashGamesRunner> m_runner;
    HashGamesResult m_result;
};

} // namespace RetroManager
