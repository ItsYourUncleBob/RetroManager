#include "Import/ImportRunner.h"

#include <format>

#include "Import/ImportPlanTask.h"
#include "Import/ImportReadTask.h"
#include "Import/ImportReader.h"
#include "Import/ImportService.h"
#include "Import/ImportSnapshotBuilder.h"

namespace RetroManager
{

using namespace GenericData;

// The step of the apply phase, posted to the main thread queue once per slice.
class ImportRunner::StepTask : public GDMainThreadTask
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

ImportRunner::ImportRunner(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, ImportRequest request, const RetroSystemTable& table)
    : m_pool(pool), m_queue(queue), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table),
      m_handle(std::make_shared<StepHandle>()), m_cancelFlag(std::make_shared<std::atomic<bool>>(false))
{
    m_handle->runner = this;
    m_result.kind = m_request.kind;
    m_group.TaskFinished.Connect(this, &ImportRunner::OnTaskFinished);
    m_group.AllFinished.Connect(this, &ImportRunner::OnAllFinished);
}

ImportRunner::~ImportRunner()
{
    m_handle->runner = nullptr;
    *m_cancelFlag = true;
    m_group.Cancel();
    // A half-done apply is undone when the applier (its open transaction) goes.
    m_applier.reset();
}

void ImportRunner::SetProgress(ImportProgress::Phase phase, std::string label, std::size_t done, std::size_t total)
{
    m_progress.phase = phase;
    m_progress.label = std::move(label);
    m_progress.done = done;
    m_progress.total = total;
    ProgressChanged.Emit(m_progress);
}

void ImportRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    std::expected<ImportSnapshot, Error> snapshot = ImportSnapshotBuilder::Build(m_document, m_request, m_table);
    if (!snapshot)
    {
        m_result.failed = true;
        m_result.error = snapshot.error().ToString();
        Finish();
        return;
    }
    m_snapshot = std::make_shared<const ImportSnapshot>(std::move(*snapshot));
    m_sources = std::make_shared<ImportSourceSet>(m_snapshot->sources);
    m_data = std::make_shared<ImportReadData>();
    m_data->lists.resize(m_snapshot->systems.size());
    m_stage = Stage::Reading;
    m_phaseStart = std::chrono::steady_clock::now();

    std::vector<std::shared_ptr<const std::unordered_set<std::string>>> wanted(m_snapshot->systems.size());
    if (m_snapshot->onlySelectedGames)
    {
        for (std::size_t s = 0; s < m_snapshot->systems.size(); ++s)
        {
            auto set = std::make_shared<std::unordered_set<std::string>>();
            for (const ImportGameSnapshot& game : m_snapshot->systems[s].games)
                set->insert(game.values.romPath);
            wanted[s] = set;
        }
    }
    for (std::size_t s = 0; s < m_snapshot->systems.size(); ++s)
    {
        m_data->lists[s].resize(m_snapshot->sources.size());
        for (std::size_t r = 0; r < m_snapshot->sources.size(); ++r)
        {
            if (!ImportReader::IsRead(*m_snapshot, m_snapshot->sources[r]))
                continue;
            m_pool.Submit(std::make_unique<ImportReadTask>(m_snapshot, m_sources, s, r, wanted[s], m_cancelFlag), &m_group);
            ++m_tasksTotal;
        }
    }
    SetProgress(ImportProgress::Phase::Reading, "Reading the sources", 0, m_tasksTotal);
    if (m_tasksTotal == 0)
        OnAllFinished();
}

void ImportRunner::Cancel()
{
    *m_cancelFlag = true;
    m_group.Cancel();
}

void ImportRunner::OnTaskFinished(GDWorkerTask& task)
{
    if (m_stage == Stage::Reading || m_stage == Stage::Patterns)
    {
        auto& read = static_cast<ImportReadTask&>(task);
        if (task.GetState() == GDWorkerTask::State::Succeeded)
        {
            ImportListRead& slot = m_data->lists[read.SystemIndex()][read.SourceIndex()];
            if (read.IsPattern())
            {
                slot.attempted = slot.attempted || read.Read().attempted;
                slot.opened = slot.opened || read.Read().opened;
                slot.media = std::move(read.Read().media);
            }
            else
                slot = std::move(read.Read());
        }
        else if (task.GetState() == GDWorkerTask::State::Failed)
            m_data->problems.push_back(ImportProblem{{}, {}, "reading failed: " + task.FailureMessage()});
        const ImportSourceInfo& source = m_snapshot->sources[read.SourceIndex()];
        SetProgress(ImportProgress::Phase::Reading, std::format("Reading {} in {}", m_snapshot->systems[read.SystemIndex()].folderName, source.name), m_group.FinishedCount() - m_finishedBase,
                    m_tasksTotal);
    }
    else if (m_stage == Stage::Planning)
    {
        auto& planTask = static_cast<ImportPlanTask&>(task);
        if (task.GetState() == GDWorkerTask::State::Succeeded)
        {
            m_result.planSeconds = planTask.Seconds();
            m_planForApply = std::move(planTask.Plan());
        }
        else if (task.GetState() == GDWorkerTask::State::Failed)
        {
            m_result.failed = true;
            m_result.error = "planning failed: " + task.FailureMessage();
        }
    }
}

void ImportRunner::OnAllFinished()
{
    if (m_finished)
        return;
    if (m_cancelFlag->load())
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    switch (m_stage)
    {
    case Stage::Reading: StartPatternPhase(); break;
    case Stage::Patterns: StartPlanPhase(); break;
    case Stage::Planning:
        if (m_result.failed)
            Finish();
        else
            StartApplyPhase(std::move(m_planForApply));
        break;
    default: break;
    }
}

void ImportRunner::StartPatternPhase()
{
    m_result.readSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    m_stage = Stage::Patterns;
    m_tasksTotal = 0;
    m_finishedBase = m_group.FinishedCount();
    for (std::size_t s = 0; s < m_snapshot->systems.size(); ++s)
    {
        std::shared_ptr<const std::vector<std::string>> paths;
        for (std::size_t r = 0; r < m_snapshot->sources.size(); ++r)
        {
            const ImportSourceInfo& source = m_snapshot->sources[r];
            if (!source.SuppliesMetaData() || source.mediaSearchPattern.empty())
                continue;
            if (!paths)
                paths = std::make_shared<const std::vector<std::string>>(ImportReader::PatternRomPaths(*m_snapshot, *m_data, s));
            m_pool.Submit(std::make_unique<ImportReadTask>(m_snapshot, m_sources, s, r, paths, m_cancelFlag), &m_group);
            ++m_tasksTotal;
        }
    }
    if (m_tasksTotal == 0)
        StartPlanPhase();
    else
        SetProgress(ImportProgress::Phase::Reading, "Searching for media", 0, m_tasksTotal);
}

void ImportRunner::StartPlanPhase()
{
    m_result.readSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    const std::vector<ImportProblem> sourceProblems = m_sources->Problems();
    m_data->problems.insert(m_data->problems.end(), sourceProblems.begin(), sourceProblems.end());
    m_stage = Stage::Planning;
    SetProgress(ImportProgress::Phase::Planning, "Working out the changes", 0, 1);
    m_pool.Submit(std::make_unique<ImportPlanTask>(m_snapshot, m_sources, m_data, m_cancelFlag), &m_group);
}

void ImportRunner::StartApplyPhase(ImportPlan plan)
{
    m_result.TakePlan(plan);
    m_stage = Stage::Applying;
    m_phaseStart = std::chrono::steady_clock::now();
    m_applier = std::make_unique<ImportApplier>(m_document, m_stack, std::move(plan), ImportService::SystemIds(*m_snapshot), ImportService::UndoText(*m_snapshot));
    SetProgress(ImportProgress::Phase::Applying, std::format("{}: applying", ImportCommandName(m_request.kind)), 0, m_applier->Total());
    PostStep();
}

void ImportRunner::PostStep()
{
    m_queue.Post(std::make_unique<StepTask>(m_handle));
}

void ImportRunner::ApplyStep()
{
    if (m_finished || m_stage != Stage::Applying)
        return;
    if (m_cancelFlag->load())
    {
        m_applier->Abort();
        m_applier.reset();
        m_result.cancelled = true;
        Finish();
        return;
    }
    const bool done = m_applier->ApplySlice(m_sliceBudget);
    SetProgress(ImportProgress::Phase::Applying, std::format("{}: applying", ImportCommandName(m_request.kind)), m_applier->Done(), m_applier->Total());
    if (!done)
    {
        PostStep();
        return;
    }
    m_applier->Commit();
    m_result.applied = m_applier->Result();
    m_result.applySeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_phaseStart).count();
    m_applier.reset();
    Finish();
}

void ImportRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    m_stage = Stage::Finished;
    SetProgress(ImportProgress::Phase::Done, m_result.SummaryText(), m_progress.total, m_progress.total);
    Finished.Emit(m_result);
}

} // namespace RetroManager
