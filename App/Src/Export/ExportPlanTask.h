#pragma once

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
// the group's signal. A cancel before it starts means no plan; one while it runs is seen when the sources have been read.
class ExportPlanTask : public GenericData::GDWorkerTask
{
public:
    explicit ExportPlanTask(std::shared_ptr<const ExportSnapshot> snapshot, std::vector<ExportWantedFile> extra = {}) : m_snapshot(std::move(snapshot)), m_extra(std::move(extra)) {}

    void Run() override;

    // The plan, or why there is none. Main thread, after delivery.
    [[nodiscard]] std::expected<ExportRunPlan, GenericData::Error>& Plan() { return m_plan; }

private:
    std::shared_ptr<const ExportSnapshot> m_snapshot;
    std::vector<ExportWantedFile> m_extra;
    std::expected<ExportRunPlan, GenericData::Error> m_plan{std::unexpected(GenericData::Error("the plan was not made"))};
};

} // namespace RetroManager
