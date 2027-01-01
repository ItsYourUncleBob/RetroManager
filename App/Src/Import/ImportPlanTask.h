#pragma once

#include <atomic>
#include <memory>

#include "GDWorkerTask.h"
#include "Import/ImportPlan.h"
#include "Import/ImportReader.h"

namespace RetroManager
{

// Plans on a worker: reads the arcade lists when they are needed (ImportReader::ReadArcadeLists, into the data this task alone uses then), and plans
// (ImportService::PlanWithRelinks, which may look for moved ROMs in the sources).
class ImportPlanTask : public GenericData::GDWorkerTask
{
public:
    ImportPlanTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::shared_ptr<ImportReadData> data,
                   std::shared_ptr<std::atomic<bool>> cancel);
    void Run() override;
    ImportPlan& Plan() { return m_plan; }
    double Seconds() const { return m_seconds; }

private:
    std::shared_ptr<const ImportSnapshot> m_snapshot;
    std::shared_ptr<const ImportSourceSet> m_sources;
    std::shared_ptr<ImportReadData> m_data;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    ImportPlan m_plan;
    double m_seconds = 0.0;
};

} // namespace RetroManager
