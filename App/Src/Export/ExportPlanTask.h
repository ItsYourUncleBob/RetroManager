#pragma once

#include <atomic>
#include <expected>
#include <memory>
#include <vector>

#include "Error.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportSnapshot.h"
#include "Export/ExportWantedFile.h"
#include "GDWorkerTask.h"

namespace RetroManager
{

// ExportPlanBuilder on a worker: the plan of an export, made while the window stays alive. Submit it, and read Plan() in OnFinished or in
// the group's signal. A cancel before it starts means no plan; the shared flag is polled while the sources and the BIOS files are read (the task's own Cancel only before it starts).
class ExportPlanTask : public GenericData::GDWorkerTask
{
public:
    // `cancel` (may be null) is looked at while the sources are read: set it to stop the plan early (the task then has no plan).
    explicit ExportPlanTask(std::shared_ptr<const ExportSnapshot> snapshot, std::vector<ExportWantedFile> extra = {}, std::shared_ptr<std::atomic<bool>> cancel = nullptr)
        : m_snapshot(std::move(snapshot)), m_extra(std::move(extra)), m_cancel(std::move(cancel))
    {
    }

    void Run() override;

    // The plan, or why there is none. Main thread, after delivery.
    [[nodiscard]] std::expected<ExportRunPlan, GenericData::Error>& Plan() { return m_plan; }

private:
    std::shared_ptr<const ExportSnapshot> m_snapshot;
    std::vector<ExportWantedFile> m_extra;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::expected<ExportRunPlan, GenericData::Error> m_plan{std::unexpected(GenericData::Error("the plan was not made"))};
};

} // namespace RetroManager
