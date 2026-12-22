#pragma once

#include <cstddef>
#include <memory>

#include "GDWorkerTask.h"
#include "Hashing/RomHashBatchState.h"
#include "Hashing/RomHashOutcome.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Hashes one ROM on a worker. It owns copies of everything it reads and shares only the atomic state with its batch.
class RomHashTask : public GenericData::GDWorkerTask
{
public:
    RomHashTask(std::size_t index, std::shared_ptr<const FileSource> source, RomHashRequest request, std::shared_ptr<RomHashBatchState> state);

    void Run() override;

    // The position of the request in the batch.
    std::size_t Index() const { return m_index; }
    // Read it on the main thread, after delivery.
    RomHashOutcome& Outcome() { return m_outcome; }

private:
    std::size_t m_index;
    std::shared_ptr<const FileSource> m_source;
    std::shared_ptr<RomHashBatchState> m_state;
    RomHashOutcome m_outcome;
};

} // namespace RetroManager
