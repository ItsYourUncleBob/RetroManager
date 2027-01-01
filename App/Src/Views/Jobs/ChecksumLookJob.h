#pragma once

#include <set>
#include <string>

#include "GDTaskGroup.h"
#include "Hashing/ChecksumPlan.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// The first step of Write Missing Checksums (SourceChecksumLook) as a job of the status bar.
class ChecksumLookJob : public RetroRunnerJob
{
public:
    ChecksumLookJob(GenericData::GDEApplication& application, ImportSourceInfo source, std::set<std::string> arcade, std::string command);
    ~ChecksumLookJob() override;

    const std::shared_ptr<const ChecksumPlan>& Plan() const { return m_plan; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    ImportSourceInfo m_source;
    std::set<std::string> m_arcade;
    GenericData::GDTaskGroup m_group;
    std::shared_ptr<const ChecksumPlan> m_plan;
};

} // namespace RetroManager
