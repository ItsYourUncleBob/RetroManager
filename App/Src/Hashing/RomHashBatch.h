#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Hashing/RomHashBatchState.h"
#include "Hashing/RomHashOutcome.h"
#include "Hashing/RomHashProgress.h"
#include "Hashing/RomIndex.h"
#include "Signals.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Hashes the ROMs of one source on a GDWorkerPool, one task per file, and collects the results on the main thread. UI-free: the
// outcomes arrive when the main thread queue the pool was made with is drained (once per frame in the application, by hand in a tool or
// a test).
//
// The batch asks the ROM index first: a file whose size and modification time match an entry is not read (status FromIndex). Every
// result that was hashed is put into the index, and when the batch is over (finished or cancelled) the index is saved to its file.
//
// Main thread only, except what the pool does. The pool and its queue must outlive the batch. The batch may be destroyed at any time:
// it cancels its tasks, and a task that is still running keeps the source alive through the shared pointer.
class RomHashBatch : public GenericData::SignalReceiver
{
public:
    struct Options
    {
        // The index to consult and fill; may be null. The batch does not own it; keep it alive for the batch's life.
        RomIndex* index = nullptr;
        // Where to save the index when the batch is over; empty: do not save.
        std::filesystem::path indexFile;
    };

    RomHashBatch(GenericData::GDWorkerPool& pool, std::shared_ptr<const FileSource> source, std::vector<RomHashRequest> requests, Options options = {});
    ~RomHashBatch() override;
    RomHashBatch(const RomHashBatch&) = delete;
    RomHashBatch& operator=(const RomHashBatch&) = delete;

    // Answers from the index and submits the rest. Connect the signals first: files found in the index are reported (FileDone) from
    // inside Start, and when nothing is left to hash, Finished is emitted from inside Start. Call once.
    void Start();
    // Stops the hashing as soon as the running files reach a block boundary; the files not yet started come back as Cancelled.
    void Cancel();

    bool IsStarted() const { return m_started; }
    bool IsFinished() const { return m_finished; }
    RomHashProgress Progress() const;
    // One per request, in the order of the requests; the ones not yet delivered are Pending.
    const std::vector<RomHashOutcome>& Outcomes() const { return m_outcomes; }
    // Empty when the index was saved or there was nothing to save; else why saving failed.
    const std::string& IndexSaveError() const { return m_indexSaveError; }

    // Emitted on the main thread for each delivered file, in the order they finish.
    GenericData::Signal<const RomHashOutcome&> FileDone;
    // Emitted once, when every outcome has been delivered (after the index was saved).
    GenericData::Signal<> Finished;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);
    void Deliver(std::size_t index);
    void Finish();

    GenericData::GDWorkerPool& m_pool;
    std::shared_ptr<const FileSource> m_source;
    Options m_options;
    std::vector<RomHashRequest> m_requests;
    std::vector<RomHashOutcome> m_outcomes;
    std::shared_ptr<RomHashBatchState> m_state;
    GenericData::GDTaskGroup m_group;
    std::uint64_t m_bytesTotal = 0;
    std::uint64_t m_indexBytes = 0;
    std::size_t m_filesDone = 0;
    std::string m_indexSaveError;
    bool m_started = false;
    bool m_finished = false;
};

} // namespace RetroManager
