#include "Export/ExportService.h"

#include <chrono>
#include <thread>

#include "Export/ExportExecutor.h"
#include "Export/ExportPlanBuilder.h"
#include "Export/ExportSnapshotBuilder.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<ExportRunPlan, Error> ExportService::Plan(const GenericData::GDDocument& document, const ExportRequest& request, const RetroSystemTable& table,
                                                         const std::vector<ExportWantedFile>& extra)
{
    const std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(document, request, table);
    if (!snapshot)
        return std::unexpected(snapshot.error());
    return ExportPlanBuilder::Build(*snapshot, extra, nullptr);
}

ExportRunResult ExportService::Execute(ExportRunPlan plan, const ExportOptions& options, const std::atomic<bool>* cancel)
{
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, WorkerCount);
    ExportExecutor executor(pool, std::make_shared<const ExportRunPlan>(std::move(plan)), options);
    executor.Start();
    bool cancelled = false;
    while (!executor.IsFinished())
    {
        if (!cancelled && cancel != nullptr && cancel->load())
        {
            cancelled = true;
            executor.Cancel();
        }
        if (queue.Drain() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return executor.Result();
}

std::expected<ExportRunResult, Error> ExportService::Run(const GenericData::GDDocument& document, const ExportRequest& request, const RetroSystemTable& table,
                                                          const ExportOptions& options)
{
    std::expected<ExportRunPlan, Error> plan = Plan(document, request, table);
    if (!plan)
        return std::unexpected(plan.error());
    return Execute(std::move(*plan), options);
}

} // namespace RetroManager
