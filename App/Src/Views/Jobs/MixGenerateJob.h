#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Imaging/MixGenerateTypes.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// A generate run of mix pictures (MixGenerateTask) under the progress dialog: the label says how far it is ("Generating mix images: 12 of 40"), Cancel
// stops it between pictures (the pictures made stay, the report says what was not looked at). The job ends when the task has been delivered; the report is
// read on the main thread after that. The project is not touched. Main thread only.
class MixGenerateJob : public RetroRunnerJob
{
public:
    MixGenerateJob(GenericData::GDEApplication& application, std::shared_ptr<const MixGenerateSnapshot> snapshot, std::string command);
    ~MixGenerateJob() override;

    std::string Label() const override;
    float Progress() const override;
    void Cancel() override;

    // True when the run ended (also cancelled); false when the task failed or was dropped (see Error).
    [[nodiscard]] bool HasReport() const { return m_hasReport; }
    [[nodiscard]] const MixGenerateReport& Report() const { return m_report; }
    [[nodiscard]] const std::string& Error() const { return m_error; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    std::shared_ptr<const MixGenerateSnapshot> m_snapshot;
    std::shared_ptr<MixGenerateProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    MixGenerateReport m_report;
    std::string m_error;
    bool m_hasReport = false;
};

} // namespace RetroManager
