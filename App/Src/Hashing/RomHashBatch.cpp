#include "Hashing/RomHashBatch.h"

#include <algorithm>

#include "Hashing/RomHashTask.h"

namespace RetroManager
{

RomHashBatch::RomHashBatch(GenericData::GDWorkerPool& pool, std::shared_ptr<const FileSource> source, std::vector<RomHashRequest> requests, Options options)
    : m_pool(pool), m_source(std::move(source)), m_options(std::move(options)), m_requests(std::move(requests)), m_state(std::make_shared<RomHashBatchState>())
{
    m_outcomes.resize(m_requests.size());
    for (std::size_t i = 0; i < m_requests.size(); ++i)
    {
        m_outcomes[i].request = m_requests[i];
        m_bytesTotal += m_requests[i].size;
    }
    m_group.TaskFinished.Connect(this, &RomHashBatch::OnTaskFinished);
}

RomHashBatch::~RomHashBatch()
{
    m_state->cancelled = true;
}

void RomHashBatch::Start()
{
    if (m_started)
        return;
    m_started = true;
    std::vector<std::size_t> misses;
    for (std::size_t i = 0; i < m_requests.size(); ++i)
    {
        const RomHashRequest& request = m_requests[i];
        const RomIndexEntry* known = m_options.index != nullptr ? m_options.index->Lookup(request.key, request.size, request.modifiedTime) : nullptr;
        if (known == nullptr)
        {
            misses.push_back(i);
            continue;
        }
        m_outcomes[i].status = RomHashOutcome::Status::FromIndex;
        m_outcomes[i].result = known->hash;
        m_indexBytes += request.size;
        Deliver(i);
    }
    for (const std::size_t i : misses)
        m_pool.Submit(std::make_unique<RomHashTask>(i, m_source, m_requests[i], m_state), &m_group);
    if (misses.empty())
        Finish();
}

void RomHashBatch::Cancel()
{
    m_state->cancelled = true;
    m_group.Cancel();
}

RomHashProgress RomHashBatch::Progress() const
{
    RomHashProgress progress;
    progress.filesTotal = m_requests.size();
    progress.filesDone = m_filesDone;
    progress.bytesTotal = m_bytesTotal;
    progress.bytesDone = std::min(m_bytesTotal, m_indexBytes + m_state->bytesDone.load());
    progress.finished = m_finished;
    progress.cancelled = m_state->cancelled.load();
    return progress;
}

void RomHashBatch::Deliver(std::size_t index)
{
    ++m_filesDone;
    FileDone.Emit(m_outcomes[index]);
}

void RomHashBatch::OnTaskFinished(GenericData::GDWorkerTask& task)
{
    RomHashTask& hashTask = static_cast<RomHashTask&>(task);
    RomHashOutcome& outcome = m_outcomes[hashTask.Index()];
    outcome = std::move(hashTask.Outcome());
    if (task.GetState() == GenericData::GDWorkerTask::State::Cancelled)
        outcome.status = RomHashOutcome::Status::Cancelled;
    else if (task.GetState() == GenericData::GDWorkerTask::State::Failed)
    {
        outcome.status = RomHashOutcome::Status::Failed;
        outcome.error = task.FailureMessage();
    }
    if (outcome.status == RomHashOutcome::Status::Hashed && m_options.index != nullptr)
    {
        RomIndexEntry entry;
        entry.relativePath = outcome.request.key;
        entry.size = outcome.request.size;
        entry.modifiedTime = outcome.request.modifiedTime;
        entry.hash = outcome.result;
        m_options.index->Update(std::move(entry));
    }
    Deliver(hashTask.Index());
    if (m_group.OutstandingCount() == 0)
        Finish();
}

void RomHashBatch::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_options.index != nullptr && !m_options.indexFile.empty() && m_options.index->IsDirty())
    {
        if (const std::expected<void, GenericData::Error> saved = m_options.index->Save(m_options.indexFile); !saved)
            m_indexSaveError = saved.error().ToString();
    }
    Finished.Emit();
}

} // namespace RetroManager
