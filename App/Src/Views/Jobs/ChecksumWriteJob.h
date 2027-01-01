#pragma once

#include <filesystem>
#include <memory>
#include <set>
#include <string>

#include "Hashing/SourceChecksumRunner.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// The second step of Write Missing Checksums (SourceChecksumRunner) as a job of the status bar. After Cancel the job ends when the
// runner has, so that the lists already written are reported.
class ChecksumWriteJob : public RetroRunnerJob
{
public:
    ChecksumWriteJob(GenericData::GDEApplication& application, std::shared_ptr<const ChecksumPlan> plan, std::set<std::string> systems,
                     std::filesystem::path projectFolder, std::string command);
    ~ChecksumWriteJob() override;

    const ChecksumResult& Result() const { return m_result; }
    void Cancel() override;

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnRunnerFinished(const ChecksumResult& result);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<const ChecksumPlan> m_plan;
    std::set<std::string> m_systems;
    std::filesystem::path m_projectFolder;
    std::unique_ptr<SourceChecksumRunner> m_runner;
    ChecksumResult m_result;
};

} // namespace RetroManager
