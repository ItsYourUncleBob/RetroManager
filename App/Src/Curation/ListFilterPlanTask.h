#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "Curation/ListFile.h"
#include "Curation/ListFilterPlan.h"
#include "Curation/ListFilterSnapshot.h"
#include "GDWorkerTask.h"
#include "GameNames/LaunchBoxNameIndex.h"

namespace RetroManager
{

// Reads the list file and runs ListFilterPlanner on a worker.
class ListFilterPlanTask : public GenericData::GDWorkerTask
{
public:
    ListFilterPlanTask(std::shared_ptr<const ListFilterSnapshot> snapshot, std::shared_ptr<const LaunchBoxNameIndex> index, std::shared_ptr<std::atomic<bool>> cancel)
        : m_snapshot(std::move(snapshot)), m_index(std::move(index)), m_cancel(std::move(cancel))
    {
    }
    void Run() override;

    // Read on the main thread after delivery. Empty when the plan was made; else why the list file could not be read.
    const std::string& Error() const { return m_error; }
    ListFilterPlan& Plan() { return m_plan; }

private:
    std::shared_ptr<const ListFilterSnapshot> m_snapshot;
    std::shared_ptr<const LaunchBoxNameIndex> m_index;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    ListFilterPlan m_plan;
    std::string m_error;
};

} // namespace RetroManager
