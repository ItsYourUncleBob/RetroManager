#include "Export/ExportCopyTask.h"

#include <format>

#include "Export/ExportFileCopier.h"
#include "Export/ExportPathRules.h"

namespace RetroManager
{

void ExportCopyTask::Run()
{
    const ExportRunPlan& plan = *m_state->plan;
    const ExportRunPlanItem& item = plan.items[m_itemIndex];
    if (m_state->cancelled.load() || IsCancelled())
    {
        m_outcome.status = ExportCopyStatus::Cancelled;
        return;
    }
    std::string problem;
    const std::shared_ptr<const FileSource> source = m_state->SourceForThisThread(item.sourceIndex, problem);
    if (!source)
    {
        m_outcome.status = ExportCopyStatus::Failed;
        m_outcome.error = std::format("the source '{}' cannot be opened: {}", item.origin.sourceName, problem);
        return;
    }
    ExportCopyRequest request;
    request.source = source.get();
    request.sharePath = item.origin.sharePath;
    request.target = ExportPathRules::ToNative(plan.root, item.path);
    request.expectedSize = item.origin.size;
    request.time = item.origin.time;
    request.replace = item.action == ExportAction::Replace;
    request.verify = m_state->verify;
    m_outcome = ExportFileCopier::Copy(request, &m_state->cancelled, &m_state->bytesDone);
}

} // namespace RetroManager
