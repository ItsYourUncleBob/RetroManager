#pragma once

#include <chrono>
#include <memory>
#include <vector>

#include "Export/ExportCopyOutcome.h"
#include "Export/ExportExecutorState.h"
#include "Export/ExportFinalizeResult.h"
#include "Export/ExportManifest.h"
#include "Export/ExportOptions.h"
#include "Export/ExportProgress.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRunResult.h"
#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Signals.h"

namespace RetroManager
{

// Runs an ExportRunPlan on a GDWorkerPool (UI-free; a job wraps it). Main thread only, except what the pool does:
//   Start    checks the destination folder, records what is about to be written in the manifest ("pending", saved) and submits one copy
//            task per file to add or replace, in order of source and path (so that reads in an image go forward);
//   copying  each task copies one file with ExportFileCopier through a reader of its own thread; as each one is delivered the manifest
//            gets its record, progress is emitted, and every few hundred files or seconds the manifest is saved (an interrupted export
//            is then resumed by the next one, which finds those files in the manifest and the rest pending);
//   finishing one task removes the files the plan removes, writes the game lists, deletes folders that became empty and saves the manifest.
// Cancel stops the copies at the next block (the part file is deleted), skips the removals and the game lists and saves the manifest; the
// result is marked cancelled. A failure of one file is recorded and the others go on; the result is marked failed. The old manifest is never
// replaced by a damaged one: every save is atomic.
//
// The pool and its queue must outlive the executor. The executor may be destroyed at any time: it cancels its tasks.
class ExportExecutor : public GenericData::SignalReceiver
{
public:
    ExportExecutor(GenericData::GDWorkerPool& pool, std::shared_ptr<const ExportRunPlan> plan, ExportOptions options = {});
    ~ExportExecutor() override;
    ExportExecutor(const ExportExecutor&) = delete;
    ExportExecutor& operator=(const ExportExecutor&) = delete;

    // Call once. A run that cannot start (no destination folder, the manifest cannot be saved) finishes at once with a failed result
    // (Finished is emitted from inside Start); connect the signals first.
    void Start();
    void Cancel();
    bool IsStarted() const { return m_started; }
    bool IsFinished() const { return m_finished; }
    const ExportProgress& Progress() const { return m_progress; }
    const ExportRunResult& Result() const { return m_result; }

    // Emitted on the main thread after each file.
    GenericData::Signal<const ExportProgress&> ProgressChanged;
    // Emitted once, when everything is done.
    GenericData::Signal<const ExportRunResult&> Finished;

private:
    void OnCopyFinished(GenericData::GDWorkerTask& task);
    void OnFinalizeFinished(GenericData::GDWorkerTask& task);
    void StartFinalize();
    void SaveManifestIfDue();
    void Finish();
    void FailAtOnce(std::string message);
    void RecordCopied(std::size_t itemIndex, const ExportCopyOutcome& outcome);

    GenericData::GDWorkerPool& m_pool;
    std::shared_ptr<const ExportRunPlan> m_plan;
    ExportOptions m_options;
    std::shared_ptr<ExportExecutorState> m_state;
    ExportManifest m_manifest;
    GenericData::GDTaskGroup m_copyGroup;
    GenericData::GDTaskGroup m_finalizeGroup;
    ExportProgress m_progress;
    ExportRunResult m_result;
    ExportFinalizeResult m_finalize;
    std::chrono::steady_clock::time_point m_start;
    std::chrono::steady_clock::time_point m_lastSave;
    std::size_t m_unsavedFiles = 0;
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelled = false;
    bool m_copyPhaseComplete = false;
    bool m_saveFailureReported = false;
};

} // namespace RetroManager
