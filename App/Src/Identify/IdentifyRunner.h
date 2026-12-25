#pragma once

#include <atomic>
#include <chrono>
#include <memory>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Identify/IdentifyApplier.h"
#include "Identify/IdentifyHits.h"
#include "Identify/IdentifySnapshot.h"
#include "Identify/IdentifyTypes.h"
#include "Identify/IdentifyWanted.h"
#include "Import/ImportProgress.h"
#include "Signals.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Identify Games running in the background (UI-free; the user interface wraps it in a job). Main thread only, except what the pool does:
//   Start    takes the snapshot of the games (main thread) and the keys to look for, then
//   finding  one task lists the DAT files of the settings (Games Config: DatPaths, LibretroDatabasePath),
//   reading  one task per DAT file; each keeps only the entries that match a wanted key, so no database is ever in memory,
//   planning one task (IdentifyPlanner),
//   applying on the main thread in slices of SliceBudget, each slice one run of the main thread queue, all in ONE transaction.
// Progress and Finished are emitted on the main thread. Cancel at any time before the apply ends leaves the project exactly as it was and
// not dirty (during the apply the transaction is undone); after the last slice it is too late and the command finishes normally. Nothing
// is written anywhere but the project's own items: no index file, nothing in a source.
//
// The pool and the queue, the document and the command stack must outlive the runner. While the apply phase runs the command stack is held
// by the open transaction: nothing else may execute commands until Finished. The runner may be destroyed at any time.
class IdentifyRunner : public GenericData::SignalReceiver
{
public:
    IdentifyRunner(GenericData::GDWorkerPool& pool, GenericData::GDMainThreadQueue& queue, GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                   IdentifyRequest request, const RetroSystemTable& table);
    ~IdentifyRunner() override;
    IdentifyRunner(const IdentifyRunner&) = delete;
    IdentifyRunner& operator=(const IdentifyRunner&) = delete;

    // Call once. A project that cannot be read, or settings with no DAT files named, finish at once with a failed result (Finished is
    // emitted from inside Start).
    void Start();
    void Cancel();
    bool IsStarted() const { return m_started; }
    bool IsRunning() const { return m_started && !m_finished; }
    bool IsFinished() const { return m_finished; }
    const ImportProgress& Progress() const { return m_progress; }
    const IdentifyResult& Result() const { return m_result; }

    // How long one slice of the apply phase may take before the main thread gets back to the loop (default 100 ms).
    void SetSliceBudget(std::chrono::milliseconds budget) { m_sliceBudget = budget; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const IdentifyResult&> Finished;

private:
    struct StepHandle
    {
        IdentifyRunner* runner = nullptr;
    };
    class StepTask;

    void OnFound(GenericData::GDWorkerTask& task);
    void OnFileRead(GenericData::GDWorkerTask& task);
    void OnAllRead();
    void StartPlan();
    void OnPlanned(GenericData::GDWorkerTask& task);
    void StartApply(IdentifyPlan plan);
    void ApplyStep();
    void PostStep();
    void Finish();
    void SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total);

    enum class Stage
    {
        NotStarted,
        Finding,
        Reading,
        Planning,
        Applying,
        Finished
    };

    GenericData::GDWorkerPool& m_pool;
    GenericData::GDMainThreadQueue& m_queue;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    IdentifyRequest m_request;
    const RetroSystemTable& m_table;

    std::shared_ptr<StepHandle> m_handle;
    std::shared_ptr<std::atomic<bool>> m_cancelFlag;
    std::shared_ptr<const IdentifySnapshot> m_snapshot;
    std::shared_ptr<const IdentifyWanted> m_wanted;
    std::shared_ptr<IdentifyHits> m_hits;
    std::unique_ptr<IdentifyApplier> m_applier;
    GenericData::GDTaskGroup m_findGroup;
    GenericData::GDTaskGroup m_readGroup;
    GenericData::GDTaskGroup m_planGroup;
    Stage m_stage = Stage::NotStarted;
    ImportProgress m_progress;
    IdentifyResult m_result;
    std::chrono::milliseconds m_sliceBudget{100};
    std::chrono::steady_clock::time_point m_phaseStart;
    std::size_t m_filesTotal = 0;
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelled = false;
};

} // namespace RetroManager
