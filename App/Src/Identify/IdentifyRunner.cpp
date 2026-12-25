#include "Identify/IdentifyRunner.h"

#include <format>

#include "GDMainThreadTask.h"
#include "Identify/DatFindTask.h"
#include "Identify/DatReadTask.h"
#include "Identify/IdentifyPlanTask.h"
#include "Identify/IdentifySnapshotBuilder.h"

namespace RetroManager
{

using namespace GenericData;

// The step of the apply phase, posted to the main thread queue once per slice.
class IdentifyRunner::StepTask : public GDMainThreadTask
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

IdentifyRunner::IdentifyRunner(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, IdentifyRequest request, const RetroSystemTable& table)
    : m_pool(pool), m_queue(queue), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table), m_handle(std::make_shared<StepHandle>()),
      m_cancelFlag(std::make_shared<std::atomic<bool>>(false))
{
    m_handle->runner = this;
    m_findGroup.TaskFinished.Connect(this, &IdentifyRunner::OnFound);
    m_readGroup.TaskFinished.Connect(this, &IdentifyRunner::OnFileRead);
    m_readGroup.AllFinished.Connect(this, &IdentifyRunner::OnAllRead);
    m_planGroup.TaskFinished.Connect(this, &IdentifyRunner::OnPlanned);
}

IdentifyRunner::~IdentifyRunner()
{
    m_handle->runner = nullptr;
    *m_cancelFlag = true;
    m_findGroup.Cancel();
    m_readGroup.Cancel();
    m_planGroup.Cancel();
    // A half-done apply is undone when the applier (its open transaction) goes.
    m_applier.reset();
}

void IdentifyRunner::SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total)
{
    m_progress.phase = phase;
    m_progress.label = std::move(label);
    m_progress.done = done;
    m_progress.total = total;
    ProgressChanged.Emit(m_progress);
}

void IdentifyRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    std::expected<IdentifySnapshot, Error> snapshot = IdentifySnapshotBuilder::Build(m_document, m_request, m_table);
    if (!snapshot)
    {
        m_result.failed = true;
        m_result.error = snapshot.error().ToString();
        Finish();
        return;
    }
    if (snapshot->datPaths.empty() && snapshot->libretroPath.empty())
    {
        m_result.failed = true;
        m_result.error = "no DAT files are named: set DatPaths (DAT files or folders) or LibretroDatabasePath in the Games Config of the project";
        Finish();
        return;
    }
    m_snapshot = std::make_shared<const IdentifySnapshot>(std::move(*snapshot));
    m_hits = std::make_shared<IdentifyHits>();
    m_phaseStart = std::chrono::steady_clock::now();
    m_stage = Stage::Finding;
    SetProgress(ImportProgress::Phase::Reading, "Looking for DAT files", 0, 1);
    m_pool.Submit(std::make_unique<DatFindTask>(m_snapshot, m_cancelFlag), &m_findGroup);
}

void IdentifyRunner::Cancel()
{
    m_cancelled = true;
    *m_cancelFlag = true;
    m_findGroup.Cancel();
    m_readGroup.Cancel();
    m_planGroup.Cancel();
}

void IdentifyRunner::OnFound(GDWorkerTask& task)
{
    if (m_finished)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    auto& find = static_cast<DatFindTask&>(task);
    if (task.GetState() != GDWorkerTask::State::Succeeded)
    {
        m_result.failed = true;
        m_result.error = "looking for the DAT files failed: " + task.FailureMessage();
        Finish();
        return;
    }
    m_wanted = find.Wanted();
    if (m_wanted->IsEmpty())
    {
        // Nothing to look for (no game has hashes): no DAT file needs reading.
        StartPlan();
        return;
    }
    DatFileList& list = find.List();
    for (const std::string& problem : list.problems)
        m_result.problems.push_back(ImportProblem{{}, {}, problem});
    m_result.filesFound = list.files.size();
    m_filesTotal = list.files.size();
    m_stage = Stage::Reading;
    if (list.files.empty())
    {
        m_result.problems.push_back(ImportProblem{{}, {}, "no DAT file was found in the places the settings name"});
        StartPlan();
        return;
    }
    for (std::size_t i = 0; i < list.files.size(); ++i)
        m_pool.Submit(std::make_unique<DatReadTask>(i, std::move(list.files[i]), m_wanted, m_cancelFlag), &m_readGroup);
    SetProgress(ImportProgress::Phase::Reading, "Reading DAT files", 0, m_filesTotal);
}

void IdentifyRunner::OnFileRead(GDWorkerTask& task)
{
    if (m_finished || m_cancelled)
        return;
    auto& read = static_cast<DatReadTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Succeeded)
    {
        const DatReadResult& result = read.Result();
        const std::string name = read.File().path.filename().string();
        if (result.unreadable)
        {
            ++m_result.filesUnreadable;
            m_result.problems.push_back(ImportProblem{name, {}, result.problems.empty() ? "the file could not be read" : result.problems.front()});
        }
        else if (!result.IsDat())
            ++m_result.filesNotDat;
        else
        {
            ++m_result.filesRead;
            m_result.entriesSeen += result.entries;
            m_result.malformedEntries += result.malformed;
            if (result.malformed != 0)
                m_result.problems.push_back(ImportProblem{name, {}, std::format("{} damaged entr{} skipped; {}", result.malformed, result.malformed == 1 ? "y" : "ies",
                                                                                  result.problems.empty() ? "" : result.problems.front())});
        }
        for (IdentifyHit& hit : read.Hits())
            m_hits->Add(std::move(hit));
    }
    else if (task.GetState() == GDWorkerTask::State::Failed)
        m_result.problems.push_back(ImportProblem{read.File().path.filename().string(), {}, "reading failed: " + task.FailureMessage()});
    SetProgress(ImportProgress::Phase::Reading, "Reading DAT files", m_readGroup.FinishedCount(), m_filesTotal);
}

void IdentifyRunner::OnAllRead()
{
    if (m_finished)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    StartPlan();
}

void IdentifyRunner::StartPlan()
{
    m_result.readSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    m_stage = Stage::Planning;
    m_phaseStart = std::chrono::steady_clock::now();
    SetProgress(ImportProgress::Phase::Planning, "Working out the names", 0, 1);
    m_pool.Submit(std::make_unique<IdentifyPlanTask>(m_snapshot, m_hits, m_cancelFlag), &m_planGroup);
}

void IdentifyRunner::OnPlanned(GDWorkerTask& task)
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
        m_result.error = "working out the names failed: " + task.FailureMessage();
        Finish();
        return;
    }
    IdentifyPlan plan = std::move(static_cast<IdentifyPlanTask&>(task).Plan());
    if (plan.cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    m_result.planSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    m_hits.reset();
    m_wanted.reset();
    m_result.gamesLooked = plan.gamesLooked;
    m_result.known = plan.known;
    m_result.unknown = plan.unknown;
    m_result.withoutHashes = plan.withoutHashes;
    m_result.renamed = plan.renamed;
    m_result.namesKept = plan.namesKept;
    m_result.duplicateNames = plan.duplicateNames;
    m_result.systems = plan.systems;
    StartApply(std::move(plan));
}

void IdentifyRunner::StartApply(IdentifyPlan plan)
{
    m_stage = Stage::Applying;
    m_phaseStart = std::chrono::steady_clock::now();
    if (plan.changes.empty())
    {
        // Nothing to change: no transaction, no undo step, the document stays as it is.
        Finish();
        return;
    }
    m_applier = std::make_unique<IdentifyApplier>(m_document, m_stack, std::move(plan), "Identify Games");
    SetProgress(ImportProgress::Phase::Applying, "Identify Games: applying", 0, m_applier->Total());
    PostStep();
}

void IdentifyRunner::PostStep()
{
    m_queue.Post(std::make_unique<StepTask>(m_handle));
}

void IdentifyRunner::ApplyStep()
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
    SetProgress(ImportProgress::Phase::Applying, "Identify Games: applying", m_applier->Done(), m_applier->Total());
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

void IdentifyRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    m_stage = Stage::Finished;
    SetProgress(ImportProgress::Phase::Done, m_result.SummaryText(), m_progress.total, m_progress.total);
    Finished.Emit(m_result);
}

} // namespace RetroManager
