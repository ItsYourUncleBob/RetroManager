#pragma once

#include <vector>

#include "Hashing/RomHashBatch.h"
#include "Signals.h"

namespace RetroManagerTests
{

// Listens to a RomHashBatch: counts what it reports and can cancel after a number of files.
class TestBatchWatcher : public GenericData::SignalReceiver
{
public:
    explicit TestBatchWatcher(RetroManager::RomHashBatch& batch, std::size_t cancelAfterFiles = 0) : m_batch(batch), m_cancelAfter(cancelAfterFiles)
    {
        batch.FileDone.Connect(this, &TestBatchWatcher::OnFileDone);
        batch.Finished.Connect(this, &TestBatchWatcher::OnFinished);
    }

    void OnFileDone(const RetroManager::RomHashOutcome& outcome)
    {
        keys.push_back(outcome.request.key);
        if (m_cancelAfter != 0 && keys.size() == m_cancelAfter)
            m_batch.Cancel();
    }
    void OnFinished()
    {
        ++finishedCount;
        finished = true;
    }

    std::vector<std::string> keys;
    int finishedCount = 0;
    bool finished = false;

private:
    RetroManager::RomHashBatch& m_batch;
    std::size_t m_cancelAfter;
};

} // namespace RetroManagerTests
