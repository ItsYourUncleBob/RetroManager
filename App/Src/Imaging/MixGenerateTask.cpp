#include "Imaging/MixGenerateTask.h"

namespace RetroManager
{

MixGenerateTask::MixGenerateTask(std::shared_ptr<const MixGenerateSnapshot> snapshot, std::shared_ptr<MixGenerateProgress> progress,
                                 std::shared_ptr<std::atomic<bool>> cancel, int workers)
    : m_snapshot(std::move(snapshot)), m_progress(std::move(progress)), m_cancel(std::move(cancel)), m_workers(workers)
{
}

void MixGenerateTask::Run()
{
    m_report = MixGenerateRun::Run(*m_snapshot, *m_cancel, m_progress.get(), m_workers);
}

} // namespace RetroManager
