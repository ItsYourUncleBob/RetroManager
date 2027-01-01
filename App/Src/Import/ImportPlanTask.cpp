#include "Import/ImportPlanTask.h"

#include <chrono>

#include "Import/ImportService.h"

namespace RetroManager
{

ImportPlanTask::ImportPlanTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::shared_ptr<ImportReadData> data,
                               std::shared_ptr<std::atomic<bool>> cancel)
    : m_snapshot(std::move(snapshot)), m_sources(std::move(sources)), m_data(std::move(data)), m_cancel(std::move(cancel))
{
}

void ImportPlanTask::Run()
{
    if (IsCancelled() || m_cancel->load())
        return;
    const auto start = std::chrono::steady_clock::now();
    ImportReader::ReadArcadeLists(*m_snapshot, *m_data, m_cancel.get());
    m_plan = ImportService::PlanWithRelinks(*m_snapshot, *m_data, *m_sources, m_cancel.get());
    m_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace RetroManager
