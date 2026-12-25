#pragma once

#include <atomic>
#include <memory>

#include "GDWorkerTask.h"
#include "Identify/IdentifyHits.h"
#include "Identify/IdentifyPlan.h"
#include "Identify/IdentifySnapshot.h"

namespace RetroManager
{

// Runs IdentifyPlanner on a worker.
class IdentifyPlanTask : public GenericData::GDWorkerTask
{
public:
    IdentifyPlanTask(std::shared_ptr<const IdentifySnapshot> snapshot, std::shared_ptr<const IdentifyHits> hits, std::shared_ptr<std::atomic<bool>> cancel)
        : m_snapshot(std::move(snapshot)), m_hits(std::move(hits)), m_cancel(std::move(cancel))
    {
    }
    void Run() override;

    // Read on the main thread after delivery.
    IdentifyPlan& Plan() { return m_plan; }

private:
    std::shared_ptr<const IdentifySnapshot> m_snapshot;
    std::shared_ptr<const IdentifyHits> m_hits;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    IdentifyPlan m_plan;
};

} // namespace RetroManager
