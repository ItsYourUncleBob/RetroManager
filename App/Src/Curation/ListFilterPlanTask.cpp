#include "Curation/ListFilterPlanTask.h"

#include "Curation/ListFileReader.h"
#include "Curation/ListFilterPlanner.h"

namespace RetroManager
{

void ListFilterPlanTask::Run()
{
    const std::expected<ListFile, GenericData::Error> list = ListFileReader::Read(m_snapshot->listFile);
    if (!list)
    {
        m_error = list.error().ToString();
        return;
    }
    m_plan = ListFilterPlanner::Plan(*m_snapshot, *list, m_index.get(), m_cancel.get());
}

} // namespace RetroManager
