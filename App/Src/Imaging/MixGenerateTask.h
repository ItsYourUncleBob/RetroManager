#pragma once

#include <atomic>
#include <memory>

#include "GDWorkerTask.h"
#include "Imaging/MixGenerateRun.h"

namespace RetroManager
{

// A generate run on a worker thread: the task owns the snapshot; the progress and the cancel flag are shared with the job that shows them. Read the
// report on the main thread after delivery (a cancelled run is a report with `cancelled` set).
class MixGenerateTask : public GenericData::GDWorkerTask
{
public:
    MixGenerateTask(std::shared_ptr<const MixGenerateSnapshot> snapshot, std::shared_ptr<MixGenerateProgress> progress, std::shared_ptr<std::atomic<bool>> cancel,
                    int workers = 0);
    void Run() override;

    [[nodiscard]] const MixGenerateReport& Report() const { return m_report; }

private:
    std::shared_ptr<const MixGenerateSnapshot> m_snapshot;
    std::shared_ptr<MixGenerateProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    int m_workers;
    MixGenerateReport m_report;
};

} // namespace RetroManager
