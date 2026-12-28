#include "Export/ExportCopyTask.h"

#include <format>

#include "Export/ExportComposedMedia.h"
#include "Export/ExportFileCopier.h"
#include "Export/ExportPathRules.h"
#include "Path.h"
#include "Sources/ShareFolder.h"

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
    if (item.origin.kind == ExportOriginKind::Composed)
    {
        RunComposed(plan, item);
        return;
    }
    std::string problem;
    std::shared_ptr<const FileSource> source;
    std::string sharePath = item.origin.sharePath;
    if (item.origin.kind == ExportOriginKind::Source)
    {
        source = m_state->SourceForThisThread(item.sourceIndex, problem);
    }
    else
    {
        // A local file is read through a folder source made of its own folder.
        const std::filesystem::path file = GenericData::Path::FromUtf8(item.origin.localFile);
        std::expected<std::unique_ptr<ShareFolder>, GenericData::Error> folder = ShareFolder::Open(file.parent_path());
        if (folder)
            source = std::shared_ptr<const FileSource>(std::move(*folder));
        else
            problem = folder.error().ToString();
        sharePath = "/" + GenericData::Path::ToNativeUtf8(file.filename());
    }
    if (!source)
    {
        m_outcome.status = ExportCopyStatus::Failed;
        m_outcome.error = std::format("the source '{}' cannot be opened: {}", item.origin.sourceName, problem);
        return;
    }
    ExportCopyRequest request;
    request.source = source.get();
    request.sharePath = sharePath;
    request.target = ExportPathRules::ToNative(plan.root, item.path);
    request.expectedSize = item.origin.size;
    request.time = item.origin.time;
    request.replace = item.action == ExportAction::Replace;
    request.verify = m_state->verify;
    m_outcome = ExportFileCopier::Copy(request, &m_state->cancelled, &m_state->bytesDone);
}

// A mix picture: composed here, on the worker, from the plan of the item (nothing is read from a source). The progress counts the estimate
// the plan holds for it once the picture is done or has failed, so the bytes done never pass the total whatever the real size is.
void ExportCopyTask::RunComposed(const ExportRunPlan& plan, const ExportRunPlanItem& item)
{
    if (item.plan == nullptr)
    {
        m_outcome.status = ExportCopyStatus::Failed;
        m_outcome.error = "the plan has no mix plan for this picture";
        return;
    }
    m_outcome = ExportComposedMedia::Write(*item.plan, ExportPathRules::ToNative(plan.root, item.path), item.action == ExportAction::Replace, &m_state->cancelled);
    if (m_outcome.status != ExportCopyStatus::Cancelled)
        m_state->bytesDone += item.size;
}

} // namespace RetroManager
