#pragma once

#include <chrono>
#include <memory>

#include "Curation/BulkApplier.h"
#include "Curation/BulkPlan.h"
#include "Curation/BulkResult.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "Import/ImportProgress.h"
#include "Signals.h"

namespace RetroManager
{

// A bulk command's apply phase running in slices of SliceBudget on the main thread queue (UI-free; the user interface wraps it in a job),
// all in ONE transaction: one undo step. Cancel before the last slice undoes what was applied and leaves the project as it was. The plan
// is made by the caller (BulkPlanner), so the project is read once, when the command is started.
//
// The queue, the document and the command stack must outlive the runner. While the runner works the command stack is held by the open
// transaction. The runner may be destroyed at any time (a half-done apply is undone).
class BulkRunner : public GenericData::SignalReceiver
{
public:
    BulkRunner(GenericData::GDMainThreadQueue& queue, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, BulkPlan plan);
    ~BulkRunner() override;
    BulkRunner(const BulkRunner&) = delete;
    BulkRunner& operator=(const BulkRunner&) = delete;

    // Call once. A plan with nothing to change finishes at once (Finished is emitted from inside Start).
    void Start();
    void Cancel();
    bool IsRunning() const { return m_started && !m_finished; }
    bool IsFinished() const { return m_finished; }
    const BulkResult& Result() const { return m_result; }

    void SetSliceBudget(std::chrono::milliseconds budget) { m_sliceBudget = budget; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const BulkResult&> Finished;

private:
    struct StepHandle
    {
        BulkRunner* runner = nullptr;
    };
    class StepTask;

    void PostStep();
    void ApplyStep();
    void Finish();
    void SetProgress(ImportProgress::Phase phase, std::size_t done, std::size_t total);

    GenericData::GDMainThreadQueue& m_queue;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    BulkPlan m_plan;
    std::shared_ptr<StepHandle> m_handle;
    std::unique_ptr<BulkApplier> m_applier;
    ImportProgress m_progress;
    BulkResult m_result;
    std::chrono::milliseconds m_sliceBudget{100};
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelled = false;
};

} // namespace RetroManager
