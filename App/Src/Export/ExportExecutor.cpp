#include "Export/ExportExecutor.h"

#include <algorithm>
#include <filesystem>
#include <format>

#include "Export/ExportCopyOutcome.h"
#include "Export/ExportCopyTask.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportFinalizeTask.h"
#include "Export/ExportPathRules.h"

namespace RetroManager
{

using GenericData::GDWorkerTask;

namespace fs = std::filesystem;

namespace
{

// Copies in the order of the source and the path inside it: reads from an image go forward through the directories.
struct ByReadOrder
{
    const std::vector<ExportRunPlanItem>* items;
    bool operator()(std::size_t a, std::size_t b) const
    {
        const ExportRunPlanItem& x = (*items)[a];
        const ExportRunPlanItem& y = (*items)[b];
        if (x.sourceIndex != y.sourceIndex)
            return x.sourceIndex < y.sourceIndex;
        return x.origin.sharePath < y.origin.sharePath;
    }
};

} // namespace

ExportExecutor::ExportExecutor(GenericData::GDWorkerPool& pool, std::shared_ptr<const ExportRunPlan> plan, ExportOptions options)
    : m_pool(pool), m_plan(std::move(plan)), m_options(options), m_state(std::make_shared<ExportExecutorState>(m_plan, options.verify))
{
    m_copyGroup.TaskFinished.Connect(this, &ExportExecutor::OnCopyFinished);
    m_finalizeGroup.TaskFinished.Connect(this, &ExportExecutor::OnFinalizeFinished);
}

ExportExecutor::~ExportExecutor()
{
    m_state->cancelled = true;
}

void ExportExecutor::FailAtOnce(std::string message)
{
    m_result.failed = true;
    m_result.error = std::move(message);
    Finish();
}

void ExportExecutor::Start()
{
    if (m_started)
        return;
    m_started = true;
    m_start = std::chrono::steady_clock::now();
    m_lastSave = m_start;
    m_result.mode = m_plan->mode;
    m_result.problems = m_plan->problems;
    m_result.kept = m_plan->kept;
    m_result.conflicts = m_plan->conflicts;
    m_progress.phase = ExportProgress::Phase::Copying;
    m_progress.bytesTotal = m_plan->bytesToCopy;

    std::error_code ec;
    if (!fs::is_directory(m_plan->root, ec))
    {
        FailAtOnce(std::format("the destination folder '{}' does not exist (is the device or share connected?); nothing was exported", m_plan->root.generic_string()));
        return;
    }

    m_manifest = m_plan->manifest;
    // Files that are at the destination as wanted but that the manifest did not know (an interrupted export): ours from now on.
    for (const ExportRunPlanItem& item : m_plan->items)
    {
        if (item.action != ExportAction::Keep || !item.adopt)
            continue;
        const fs::path native = ExportPathRules::ToNative(m_plan->root, item.path);
        ExportManifestFile recorded;
        recorded.path = item.path;
        recorded.role = item.role;
        recorded.origin = item.origin;
        recorded.system = item.system;
        recorded.game = item.game;
        recorded.size = fs::file_size(native, ec);
        recorded.time = ExportFileTimes::Of(native).value_or(0);
        if (!ec)
            m_manifest.Set(std::move(recorded));
    }

    // A file that is kept and whose record does not say what it belongs to (or says something else now): the record is refreshed. The file
    // itself is not touched; the manifest is saved with the next save.
    for (const ExportRunPlanItem& item : m_plan->items)
    {
        if (item.action != ExportAction::Keep || item.adopt || (item.system.empty() && item.game.empty()))
            continue;
        const ExportManifestFile* known = m_manifest.Find(item.path);
        if (known == nullptr || (known->system == item.system && known->game == item.game))
            continue;
        ExportManifestFile refreshed = *known;
        refreshed.system = item.system;
        refreshed.game = item.game;
        m_manifest.Set(std::move(refreshed));
    }

    std::vector<std::size_t> jobs;
    std::set<std::string, std::less<>> pending;
    for (std::size_t i = 0; i < m_plan->items.size(); ++i)
    {
        const ExportAction action = m_plan->items[i].action;
        if (action == ExportAction::Add || action == ExportAction::Replace)
        {
            jobs.push_back(i);
            pending.insert(m_plan->items[i].path);
        }
    }
    m_progress.filesTotal = jobs.size();
    if (!jobs.empty() || !m_manifest.Pending().empty())
    {
        m_manifest.MarkPending(std::move(pending));
        if (const std::expected<void, GenericData::Error> saved = m_manifest.Save(m_plan->root); !saved)
        {
            FailAtOnce("the manifest cannot be saved at the destination (" + saved.error().ToString() + "); nothing was exported");
            return;
        }
    }
    std::ranges::sort(jobs, ByReadOrder{&m_plan->items});
    for (const std::size_t index : jobs)
        m_pool.Submit(std::make_unique<ExportCopyTask>(index, m_state), &m_copyGroup);
    if (jobs.empty())
        StartFinalize();
}

void ExportExecutor::Cancel()
{
    m_cancelled = true;
    m_state->cancelled = true;
    m_copyGroup.Cancel();
}

void ExportExecutor::RecordCopied(std::size_t itemIndex, const ExportCopyOutcome& outcome)
{
    const ExportRunPlanItem& item = m_plan->items[itemIndex];
    ExportManifestFile recorded;
    recorded.path = item.path;
    recorded.role = item.role;
    recorded.origin = item.origin;
    recorded.system = item.system;
    recorded.game = item.game;
    recorded.size = outcome.size;
    recorded.time = outcome.time;
    if (item.origin.kind == ExportOriginKind::Composed)
    {
        // The plan only had an estimate: the record has what was written.
        recorded.origin.size = outcome.size;
        recorded.origin.time = outcome.time;
    }
    m_manifest.Set(std::move(recorded));
    if (item.action == ExportAction::Add)
        ++m_result.added;
    else
        ++m_result.replaced;
    m_result.bytesCopied += outcome.size;
    ++m_unsavedFiles;
}

void ExportExecutor::OnCopyFinished(GDWorkerTask& task)
{
    ExportCopyTask& copy = static_cast<ExportCopyTask&>(task);
    const ExportRunPlanItem& item = m_plan->items[copy.ItemIndex()];
    ExportCopyOutcome outcome = copy.Outcome();
    // A task cancelled while it ran may still have finished the file (the copy says so itself); one that never ran has the default outcome.
    if (task.GetState() == GDWorkerTask::State::Failed)
    {
        outcome.status = ExportCopyStatus::Failed;
        outcome.error = task.FailureMessage();
    }
    switch (outcome.status)
    {
    case ExportCopyStatus::Copied:
        RecordCopied(copy.ItemIndex(), outcome);
        break;
    case ExportCopyStatus::Cancelled:
        m_cancelled = true;
        break;
    case ExportCopyStatus::Conflict:
    {
        ExportProblem problem;
        problem.kind = ExportProblemKind::Conflict;
        problem.path = item.path;
        problem.message = outcome.error;
        m_result.problems.push_back(std::move(problem));
        ++m_result.conflicts;
        break;
    }
    case ExportCopyStatus::Failed:
        m_result.failures.push_back({item.path, outcome.error});
        break;
    }
    ++m_progress.filesDone;
    m_progress.bytesDone = m_state->bytesDone.load();
    m_progress.lastPath = item.path;
    SaveManifestIfDue();
    ProgressChanged.Emit(m_progress);
    if (m_copyGroup.OutstandingCount() == 0)
        StartFinalize();
}

void ExportExecutor::SaveManifestIfDue()
{
    const auto now = std::chrono::steady_clock::now();
    const bool dueByCount = m_unsavedFiles >= m_options.manifestSaveFiles;
    const bool dueByTime = m_unsavedFiles != 0 && std::chrono::duration<double>(now - m_lastSave).count() >= m_options.manifestSaveSeconds;
    if (!dueByCount && !dueByTime)
        return;
    m_lastSave = now;
    m_unsavedFiles = 0;
    if (const std::expected<void, GenericData::Error> saved = m_manifest.Save(m_plan->root); !saved && !m_saveFailureReported)
    {
        m_saveFailureReported = true;
        m_result.failures.push_back({"the manifest", "cannot be saved while exporting (" + saved.error().ToString() + "); it is tried again at the end"});
    }
}

void ExportExecutor::StartFinalize()
{
    m_copyPhaseComplete = !m_cancelled && !m_state->cancelled.load();
    m_progress.phase = ExportProgress::Phase::Finishing;
    ProgressChanged.Emit(m_progress);
    m_pool.Submit(std::make_unique<ExportFinalizeTask>(m_state, std::move(m_manifest), m_copyPhaseComplete), &m_finalizeGroup);
}

void ExportExecutor::OnFinalizeFinished(GDWorkerTask& task)
{
    ExportFinalizeTask& finalize = static_cast<ExportFinalizeTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded)
    {
        m_manifest = std::move(finalize.Manifest());
        m_finalize = std::move(finalize.Result());
    }
    else
    {
        m_result.failures.push_back({"the last step", task.GetState() == GDWorkerTask::State::Failed ? task.FailureMessage() : "was cancelled"});
    }
    Finish();
}

void ExportExecutor::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    m_result.cancelled = m_cancelled || m_state->cancelled.load();
    m_result.removed = m_finalize.removed;
    m_result.forgotten = m_finalize.forgotten;
    m_result.bytesRemoved = m_finalize.bytesRemoved;
    m_result.gameListsWritten = m_finalize.gameListsWritten;
    m_result.gameListsKept = m_finalize.gameListsKept;
    m_result.entriesAdded = m_finalize.entriesAdded;
    m_result.entriesUpdated = m_finalize.entriesUpdated;
    m_result.entriesRemoved = m_finalize.entriesRemoved;
    for (ExportFailure& failure : m_finalize.failures)
        m_result.failures.push_back(std::move(failure));
    for (ExportProblem& problem : m_finalize.problems)
        m_result.problems.push_back(std::move(problem));
    m_result.removedFiles = std::move(m_finalize.removedFiles);
    if (!m_result.failures.empty() || m_plan->HasFailureProblem())
        m_result.failed = true;
    m_result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    m_progress.phase = ExportProgress::Phase::Done;
    m_progress.bytesDone = m_state->bytesDone.load();
    Finished.Emit(m_result);
}

} // namespace RetroManager
