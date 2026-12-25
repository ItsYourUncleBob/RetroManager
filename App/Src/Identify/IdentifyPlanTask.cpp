#include "Identify/IdentifyPlanTask.h"

#include "Identify/IdentifyPlanner.h"

namespace RetroManager
{

void IdentifyPlanTask::Run()
{
    m_plan = IdentifyPlanner::Plan(*m_snapshot, *m_hits, m_cancel.get());
}

} // namespace RetroManager
