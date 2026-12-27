#include "Export/ExportPlanTask.h"

#include "Export/ExportPlanBuilder.h"

namespace RetroManager
{

void ExportPlanTask::Run()
{
    if (IsCancelled())
        return;
    m_plan = ExportPlanBuilder::Build(*m_snapshot, m_extra, m_cancel.get());
}

} // namespace RetroManager
