#pragma once

#include <memory>

#include "Export/ExportCopyOutcome.h"
#include "Export/ExportExecutorState.h"
#include "GDWorkerTask.h"

namespace RetroManager
{

// Copies one file of the plan (an Add or a Replace) on a worker.
class ExportCopyTask : public GenericData::GDWorkerTask
{
public:
    ExportCopyTask(std::size_t itemIndex, std::shared_ptr<ExportExecutorState> state) : m_itemIndex(itemIndex), m_state(std::move(state)) {}

    void Run() override;

    [[nodiscard]] std::size_t ItemIndex() const { return m_itemIndex; }
    [[nodiscard]] const ExportCopyOutcome& Outcome() const { return m_outcome; }

private:
    void RunComposed(const ExportRunPlan& plan, const ExportRunPlanItem& item);

    std::size_t m_itemIndex;
    std::shared_ptr<ExportExecutorState> m_state;
    ExportCopyOutcome m_outcome;
};

} // namespace RetroManager
