#pragma once

#include <atomic>
#include <expected>
#include <memory>
#include <vector>

#include "Error.h"
#include "Export/ExportOptions.h"
#include "Export/ExportRequest.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRunResult.h"
#include "Export/ExportWantedFile.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Export as synchronous calls (tests, tools); the application runs the same pieces on a job: ExportPlanTask, then ExportExecutor. Call from
// the main thread. The shape for a dialog is plan first, show it, then execute the same plan:
//   auto plan = ExportService::Plan(document, request, table);   // writes nothing
//   ... show plan->SummaryText(), plan->problems ...
//   ExportRunResult result = ExportService::Execute(std::move(*plan), options);
class ExportService
{
public:
    ExportService() = delete;

    // The plan of an export of the project to a destination. `extra`: files other producers want. An Error: see ExportPlanBuilder.
    [[nodiscard]] static std::expected<ExportRunPlan, GenericData::Error> Plan(const GenericData::GDDocument& document, const ExportRequest& request,
                                                                               const RetroSystemTable& table, const std::vector<ExportWantedFile>& extra = {});

    // Runs a plan on a pool of its own and waits (draining the main thread queue itself). `cancel` (may be null) is looked at while waiting.
    [[nodiscard]] static ExportRunResult Execute(ExportRunPlan plan, const ExportOptions& options = {}, const std::atomic<bool>* cancel = nullptr);

    // Plan and execute. An Error only when there is no plan; everything that goes wrong afterwards is in the result.
    [[nodiscard]] static std::expected<ExportRunResult, GenericData::Error> Run(const GenericData::GDDocument& document, const ExportRequest& request,
                                                                                const RetroSystemTable& table, const ExportOptions& options = {});

    // Threads the service's pool uses (copies run in parallel up to this many; each has its own reader of an image).
    static constexpr std::size_t WorkerCount = 4;
};

} // namespace RetroManager
