#include "Curation/BulkRunner.h"

#include "Curation/BulkCommandNames.h"
#include "GDMainThreadTask.h"

namespace RetroManager
{

using namespace GenericData;

// The step of the apply phase, posted to the main thread queue once per slice.
class BulkRunner::StepTask : public GDMainThreadTask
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

BulkRunner::BulkRunner(GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, BulkPlan plan)
    : m_queue(queue), m_document(document), m_stack(stack), m_plan(std::move(plan)), m_handle(std::make_shared<StepHandle>())
{
    m_handle->runner = this;
}

BulkRunner::~BulkRunner()
{
    m_handle->runner = nullptr;
    // A half-done apply is undone when the applier (its open transaction) goes.
    m_applier.reset();
}

void BulkRunner::SetProgress(ImportProgress::Phase phase, std::size_t done, std::size_t total)
{
    m_progress.phase = phase;
    m_progress.label = std::string(BulkCommandNames::Label(m_plan.kind));
    m_progress.done = done;
    m_progress.total = total;
    ProgressChanged.Emit(m_progress);
}

void BulkRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    if (m_plan.IsEmpty())
    {
        m_result.kind = m_plan.kind;
        m_result.systemsLooked = m_plan.systemsLooked;
        m_result.gamesLooked = m_plan.gamesLooked;
        m_result.lines = m_plan.lines;
        Finish();
        return;
    }
    m_applier = std::make_unique<BulkApplier>(m_document, m_stack, std::move(m_plan));
    SetProgress(ImportProgress::Phase::Applying, 0, m_applier->Total());
    PostStep();
}

void BulkRunner::Cancel()
{
    m_cancelled = true;
}

void BulkRunner::PostStep()
{
    m_queue.Post(std::make_unique<StepTask>(m_handle));
}

void BulkRunner::ApplyStep()
{
    if (m_finished || m_applier == nullptr)
        return;
    if (m_cancelled)
    {
        m_applier->Abort();
        m_applier.reset();
        m_result.kind = m_plan.kind;
        m_result.cancelled = true;
        Finish();
        return;
    }
    const bool done = m_applier->ApplySlice(m_sliceBudget);
    SetProgress(ImportProgress::Phase::Applying, m_applier->Done(), m_applier->Total());
    if (!done)
    {
        PostStep();
        return;
    }
    m_applier->Commit();
    m_result = m_applier->Result();
    m_applier.reset();
    Finish();
}

void BulkRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    SetProgress(ImportProgress::Phase::Done, m_progress.total, m_progress.total);
    Finished.Emit(m_result);
}

} // namespace RetroManager
