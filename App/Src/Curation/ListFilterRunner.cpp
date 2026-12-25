#include "Curation/ListFilterRunner.h"

#include <format>

#include "Curation/ListFilterPlanTask.h"
#include "Curation/ListFilterSnapshotBuilder.h"
#include "GDMainThreadTask.h"
#include "GameNames/LaunchBoxIndexBuilder.h"
#include "GameNames/LaunchBoxIndexTask.h"
#include "Path.h"

namespace RetroManager
{

using namespace GenericData;

// The step of the apply phase, posted to the main thread queue once per slice.
class ListFilterRunner::StepTask : public GDMainThreadTask
{
public:
    explicit StepTask(std::shared_ptr<StepHandle> handle) : m_handle(std::move(handle)) {}
    void RunOnMain() override
    {
        if (m_handle->runner != nullptr)
            m_handle->runner->ApplyStep();
    }

private:
    std::shared_ptr<StepHandle> m_handle;
};

ListFilterRunner::ListFilterRunner(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, ListFilterRequest request,
                                   const RetroSystemTable& table)
    : m_pool(pool), m_queue(queue), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table), m_handle(std::make_shared<StepHandle>()),
      m_cancelFlag(std::make_shared<std::atomic<bool>>(false))
{
    m_handle->runner = this;
    m_indexGroup.TaskFinished.Connect(this, &ListFilterRunner::OnIndexed);
    m_planGroup.TaskFinished.Connect(this, &ListFilterRunner::OnPlanned);
}

ListFilterRunner::~ListFilterRunner()
{
    m_handle->runner = nullptr;
    *m_cancelFlag = true;
    m_indexGroup.Cancel();
    m_planGroup.Cancel();
    // A half-done apply is undone when the applier (its open transaction) goes.
    m_applier.reset();
}

void ListFilterRunner::SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total)
{
    m_progress.phase = phase;
    m_progress.label = std::move(label);
    m_progress.done = done;
    m_progress.total = total;
    ProgressChanged.Emit(m_progress);
}

void ListFilterRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    m_result.listFileName = Path::ToUtf8(m_request.listFile.filename());
    std::expected<ListFilterSnapshot, Error> snapshot = ListFilterSnapshotBuilder::Build(m_document, m_request, m_table);
    if (!snapshot)
    {
        m_result.failed = true;
        m_result.error = snapshot.error().ToString();
        Finish();
        return;
    }
    m_snapshot = std::make_shared<const ListFilterSnapshot>(std::move(*snapshot));
    m_result.systemName = m_snapshot->systemName;
    m_result.gamesLooked = m_snapshot->games.size();
    m_phaseStart = std::chrono::steady_clock::now();
    if (!m_useLaunchBox)
        m_result.launchBoxNote = "not used; the games are matched by title only";
    else if (m_snapshot->platforms.empty())
        m_result.launchBoxNote = "the system has no LaunchBox platform; the games are matched by title only";
    else if (m_snapshot->launchBoxFolder.empty())
        m_result.launchBoxNote = "the project names no scrape cache folder (ScrapeCacheRoot); the games are matched by title only";
    else if (!LaunchBoxIndexBuilder::HasData(m_snapshot->launchBoxFolder))
        m_result.launchBoxNote = std::format("no Metadata.xml in {}; the games are matched by title only", Path::ToNativeUtf8(m_snapshot->launchBoxFolder));
    if (!m_result.launchBoxNote.empty())
    {
        StartPlan();
        return;
    }
    m_stage = Stage::Indexing;
    SetProgress(ImportProgress::Phase::Reading, "Reading the LaunchBox data", 0, 1);
    m_pool.Submit(std::make_unique<LaunchBoxIndexTask>(m_snapshot->launchBoxFolder, m_cancelFlag), &m_indexGroup);
}

void ListFilterRunner::Cancel()
{
    m_cancelled = true;
    *m_cancelFlag = true;
    m_indexGroup.Cancel();
    m_planGroup.Cancel();
}

void ListFilterRunner::OnIndexed(GDWorkerTask& task)
{
    if (m_finished)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    auto& indexTask = static_cast<LaunchBoxIndexTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded && indexTask.Index() != nullptr)
        m_index = indexTask.Index();
    else
        m_result.launchBoxNote = std::format("the data could not be read ({}); the games are matched by title only",
                                             task.GetState() == GDWorkerTask::State::Succeeded ? indexTask.Error() : task.FailureMessage());
    m_result.indexSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    StartPlan();
}

void ListFilterRunner::StartPlan()
{
    m_stage = Stage::Planning;
    m_phaseStart = std::chrono::steady_clock::now();
    SetProgress(ImportProgress::Phase::Planning, "Matching the games against the list", 0, 1);
    m_pool.Submit(std::make_unique<ListFilterPlanTask>(m_snapshot, m_index, m_cancelFlag), &m_planGroup);
}

void ListFilterRunner::OnPlanned(GDWorkerTask& task)
{
    if (m_finished)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    if (task.GetState() != GDWorkerTask::State::Succeeded)
    {
        m_result.failed = true;
        m_result.error = "matching the games failed: " + task.FailureMessage();
        Finish();
        return;
    }
    auto& planTask = static_cast<ListFilterPlanTask&>(task);
    if (!planTask.Error().empty())
    {
        m_result.failed = true;
        m_result.error = planTask.Error();
        Finish();
        return;
    }
    ListFilterPlan plan = std::move(planTask.Plan());
    if (plan.cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    m_result.planSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    // The counts of the plan, with what the runner knows added.
    const std::string note = m_result.launchBoxNote;
    const double indexSeconds = m_result.indexSeconds;
    const double planSeconds = m_result.planSeconds;
    const std::string fileName = m_result.listFileName;
    m_result = std::move(plan.counts);
    m_result.listFileName = fileName;
    m_result.launchBoxNote = note;
    m_result.indexSeconds = indexSeconds;
    m_result.planSeconds = planSeconds;
    if (m_result.launchBoxUsed && m_result.launchBoxNote.empty())
        m_result.launchBoxNote = std::format("{} games known; entries matched by id first", m_result.launchBoxGames);
    StartApply(std::move(plan));
}

void ListFilterRunner::StartApply(ListFilterPlan plan)
{
    m_stage = Stage::Applying;
    m_phaseStart = std::chrono::steady_clock::now();
    if (plan.changes.empty())
    {
        // Nothing to change: no transaction, no undo step, the document stays as it is.
        Finish();
        return;
    }
    m_applier = std::make_unique<ListFilterApplier>(m_document, m_stack, std::move(plan), "Filter By List File");
    SetProgress(ImportProgress::Phase::Applying, "Filter By List File: applying", 0, m_applier->Total());
    PostStep();
}

void ListFilterRunner::PostStep()
{
    m_queue.Post(std::make_unique<StepTask>(m_handle));
}

void ListFilterRunner::ApplyStep()
{
    if (m_finished || m_stage != Stage::Applying || m_applier == nullptr)
        return;
    if (m_cancelled)
    {
        m_applier->Abort();
        m_applier.reset();
        m_result.cancelled = true;
        Finish();
        return;
    }
    const bool done = m_applier->ApplySlice(m_sliceBudget);
    SetProgress(ImportProgress::Phase::Applying, "Filter By List File: applying", m_applier->Done(), m_applier->Total());
    if (!done)
    {
        PostStep();
        return;
    }
    m_applier->Commit();
    m_result.gamesChanged = m_applier->GamesChanged();
    m_result.skipped = m_applier->Skipped();
    m_result.notes = m_applier->Notes();
    m_result.applySeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    m_applier.reset();
    Finish();
}

void ListFilterRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    m_stage = Stage::Finished;
    SetProgress(ImportProgress::Phase::Done, m_result.SummaryText(), m_progress.total, m_progress.total);
    Finished.Emit(m_result);
}

} // namespace RetroManager
