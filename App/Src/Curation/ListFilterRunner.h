#pragma once

#include <atomic>
#include <chrono>
#include <memory>

#include "Curation/ListFilterApplier.h"
#include "Curation/ListFilterSnapshot.h"
#include "Curation/ListFilterTypes.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "GameNames/LaunchBoxNameIndex.h"
#include "Import/ImportProgress.h"
#include "Signals.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Filter By List File running in the background (UI-free; the user interface wraps it in a job). Main thread only, except what the pool does:
//   Start     takes the snapshot of the system's games (main thread),
//   indexing  one task gets the LaunchBox index when the project's scrape cache folder has Metadata.xml (kept for the session; a few seconds
//             the first time),
//   planning  one task reads the list file and runs ListFilterPlanner,
//   applying  on the main thread in slices of SliceBudget, each slice one run of the main thread queue, all in ONE transaction: one undo step.
// Progress and Finished are emitted on the main thread. Cancel at any time before the apply ends leaves the project exactly as it was and not
// dirty (during the apply the transaction is undone); after the last slice it is too late and the command finishes normally. Nothing is
// written anywhere but the project's own items.
//
// The pool and the queue, the document and the command stack must outlive the runner. While the apply phase runs the command stack is held by
// the open transaction. The runner may be destroyed at any time.
class ListFilterRunner : public GenericData::SignalReceiver
{
public:
    ListFilterRunner(GenericData::GDWorkerPool& pool, GenericData::GDMainThreadQueue& queue, GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                     ListFilterRequest request, const RetroSystemTable& table);
    ~ListFilterRunner() override;
    ListFilterRunner(const ListFilterRunner&) = delete;
    ListFilterRunner& operator=(const ListFilterRunner&) = delete;

    // Call once. A system that is not in the project finishes at once with a failed result (Finished is emitted from inside Start).
    void Start();
    void Cancel();
    bool IsStarted() const { return m_started; }
    bool IsRunning() const { return m_started && !m_finished; }
    bool IsFinished() const { return m_finished; }
    const ImportProgress& Progress() const { return m_progress; }
    const ListFilterResult& Result() const { return m_result; }

    // How long one slice of the apply phase may take before the main thread gets back to the loop (default 100 ms).
    void SetSliceBudget(std::chrono::milliseconds budget) { m_sliceBudget = budget; }
    // False: do not use LaunchBox ids even when the data is there (tests, and the title-only default).
    void SetUseLaunchBox(bool use) { m_useLaunchBox = use; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const ListFilterResult&> Finished;

private:
    struct StepHandle
    {
        ListFilterRunner* runner = nullptr;
    };
    class StepTask;

    void OnIndexed(GenericData::GDWorkerTask& task);
    void StartPlan();
    void OnPlanned(GenericData::GDWorkerTask& task);
    void StartApply(ListFilterPlan plan);
    void ApplyStep();
    void PostStep();
    void Finish();
    void SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total);

    enum class Stage
    {
        NotStarted,
        Indexing,
        Planning,
        Applying,
        Finished
    };

    GenericData::GDWorkerPool& m_pool;
    GenericData::GDMainThreadQueue& m_queue;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ListFilterRequest m_request;
    const RetroSystemTable& m_table;

    std::shared_ptr<StepHandle> m_handle;
    std::shared_ptr<std::atomic<bool>> m_cancelFlag;
    std::shared_ptr<const ListFilterSnapshot> m_snapshot;
    std::shared_ptr<const LaunchBoxNameIndex> m_index;
    std::unique_ptr<ListFilterApplier> m_applier;
    GenericData::GDTaskGroup m_indexGroup;
    GenericData::GDTaskGroup m_planGroup;
    Stage m_stage = Stage::NotStarted;
    ImportProgress m_progress;
    ListFilterResult m_result;
    std::chrono::milliseconds m_sliceBudget{100};
    std::chrono::steady_clock::time_point m_phaseStart;
    bool m_useLaunchBox = true;
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelled = false;
};

} // namespace RetroManager
