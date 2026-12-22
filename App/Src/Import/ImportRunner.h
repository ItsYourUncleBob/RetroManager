#pragma once

#include <atomic>
#include <chrono>
#include <memory>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Import/ImportApplier.h"
#include "Import/ImportProgress.h"
#include "Import/ImportReadData.h"
#include "Import/ImportRequest.h"
#include "Import/ImportResult.h"
#include "Import/ImportSnapshot.h"
#include "Import/ImportSourceSet.h"
#include "Signals.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// One import command running in the background (UI-free; the user interface wraps it in a job). Main thread only, except what the pool
// does:
//   Start    takes the snapshot of the project (main thread), then
//   reading  one task per system and source on the pool (gamelists, scans, media), then the media search of pattern sources,
//   planning one task (the pure planner, and the search for moved ROMs),
//   applying on the main thread in slices of SliceBudget, each slice one run of the main thread queue, all in ONE transaction.
// Progress and Finished are emitted on the main thread. Cancel at any time before the apply ends leaves the project exactly as it was and
// not dirty (during apply the transaction is undone); after the last slice it is too late and the command finishes normally.
//
// The pool and the queue must outlive the runner, and the document and the command stack must outlive it too. While the apply phase
// runs the command stack is held by the open transaction: nothing else may execute commands until Finished (the library treats that as a
// programmer error). The runner may be destroyed at any time: it cancels its tasks and undoes a half-done apply.
class ImportRunner : public GenericData::SignalReceiver
{
public:
    ImportRunner(GenericData::GDWorkerPool& pool, GenericData::GDMainThreadQueue& queue, GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                 ImportRequest request, const RetroSystemTable& table);
    ~ImportRunner() override;
    ImportRunner(const ImportRunner&) = delete;
    ImportRunner& operator=(const ImportRunner&) = delete;

    // Call once. A snapshot that cannot be taken finishes at once with a failed result (Finished is emitted from inside Start).
    void Start();
    void Cancel();
    bool IsStarted() const { return m_started; }
    bool IsRunning() const { return m_started && !m_finished; }
    bool IsFinished() const { return m_finished; }
    const ImportProgress& Progress() const { return m_progress; }
    const ImportResult& Result() const { return m_result; }

    // How long one slice of the apply phase may take before the main thread gets back to the loop (default 100 ms).
    void SetSliceBudget(std::chrono::milliseconds budget) { m_sliceBudget = budget; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const ImportResult&> Finished;

private:
    // The handle the posted apply step holds, so that it never touches a runner that is gone.
    struct StepHandle
    {
        ImportRunner* runner = nullptr;
    };
    class StepTask;

    void OnTaskFinished(GenericData::GDWorkerTask& task);
    void OnAllFinished();
    void StartPatternPhase();
    void StartPlanPhase();
    void StartApplyPhase(ImportPlan plan);
    void ApplyStep();
    void PostStep();
    void Finish();
    void SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total);

    enum class Stage
    {
        NotStarted,
        Reading,
        Patterns,
        Planning,
        Applying,
        Finished
    };

    GenericData::GDWorkerPool& m_pool;
    GenericData::GDMainThreadQueue& m_queue;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ImportRequest m_request;
    const RetroSystemTable& m_table;

    std::shared_ptr<StepHandle> m_handle;
    std::shared_ptr<std::atomic<bool>> m_cancelFlag;
    std::shared_ptr<const ImportSnapshot> m_snapshot;
    std::shared_ptr<ImportSourceSet> m_sources;
    std::shared_ptr<ImportReadData> m_data;
    std::unique_ptr<ImportApplier> m_applier;
    ImportPlan m_planForApply;
    GenericData::GDTaskGroup m_group;
    Stage m_stage = Stage::NotStarted;
    ImportProgress m_progress;
    ImportResult m_result;
    std::chrono::milliseconds m_sliceBudget{100};
    std::chrono::steady_clock::time_point m_phaseStart;
    std::size_t m_tasksTotal = 0;
    std::size_t m_finishedBase = 0;
    bool m_started = false;
    bool m_finished = false;
};

} // namespace RetroManager
