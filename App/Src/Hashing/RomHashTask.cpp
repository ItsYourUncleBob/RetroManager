#include "Hashing/RomHashTask.h"

#include "Hashing/RomHasher.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

RomHashTask::RomHashTask(std::size_t index, std::shared_ptr<const FileSource> source, RomHashRequest request, std::shared_ptr<RomHashBatchState> state)
    : m_index(index), m_source(std::move(source)), m_state(std::move(state))
{
    m_outcome.request = std::move(request);
}

void RomHashTask::Run()
{
    if (m_state->cancelled.load() || IsCancelled())
    {
        m_outcome.status = RomHashOutcome::Status::Cancelled;
        return;
    }
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> file = m_source->OpenFile(m_outcome.request.sharePath);
    if (!file)
    {
        m_outcome.status = RomHashOutcome::Status::Failed;
        m_outcome.error = file.error().ToString();
        return;
    }
    RomHashOptions options;
    options.cancel = &m_state->cancelled;
    options.bytesDone = &m_state->bytesDone;
    std::expected<RomHashResult, GenericData::Error> hashed = RomHasher::Hash(**file, SharePath::FileName(m_outcome.request.sharePath), options);
    if (hashed)
    {
        m_outcome.status = RomHashOutcome::Status::Hashed;
        m_outcome.result = std::move(*hashed);
    }
    else if (m_state->cancelled.load())
        m_outcome.status = RomHashOutcome::Status::Cancelled;
    else
    {
        m_outcome.status = RomHashOutcome::Status::Failed;
        m_outcome.error = hashed.error().ToString();
    }
}

} // namespace RetroManager
