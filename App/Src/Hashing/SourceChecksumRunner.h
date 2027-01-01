#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Hashing/ChecksumPlan.h"
#include "Hashing/ChecksumResult.h"
#include "Hashing/RomHashBatch.h"
#include "Hashing/RomIndex.h"
#include "Import/ImportProgress.h"
#include "Signals.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// The second step of Write Missing Checksums: for one system after the other hashes the files of the plan (RomHashBatch; nothing is
// taken from the project) and then writes its list (ChecksumListWriter) before the next one starts. The ROM index is the one beside the
// project, so nothing but the lists and their backups is written into the source. A file that fails to hash is reported and the others
// are written. Cancel stops the hashing; lists already written stay.
//
// UI-free; main thread only, except what the pool does. The pool and its queue must outlive the runner.
class SourceChecksumRunner : public GenericData::SignalReceiver
{
public:
    // `systems` are the folder names to fill. `projectFolder` empty: no ROM index file.
    SourceChecksumRunner(GenericData::GDWorkerPool& pool, std::shared_ptr<const ChecksumPlan> plan, std::set<std::string> systems,
                         std::filesystem::path projectFolder);
    ~SourceChecksumRunner() override;
    SourceChecksumRunner(const SourceChecksumRunner&) = delete;
    SourceChecksumRunner& operator=(const SourceChecksumRunner&) = delete;

    void Start();
    void Cancel();
    bool IsFinished() const { return m_finished; }
    const ChecksumResult& Result() const { return m_result; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const ChecksumResult&> Finished;

private:
    void Next();
    void OnFileDone(const RomHashOutcome& outcome);
    void OnBatchFinished();
    void OnWritten(GenericData::GDWorkerTask& task);
    void Problem(std::string message);
    void Report();
    void Finish();

    GenericData::GDWorkerPool& m_pool;
    std::shared_ptr<const ChecksumPlan> m_plan;
    std::set<std::string> m_systems;
    std::filesystem::path m_indexFile;
    std::shared_ptr<const FileSource> m_source;
    RomIndex m_index;
    std::vector<std::unique_ptr<RomHashBatch>> m_batches;
    GenericData::GDTaskGroup m_writes;
    ChecksumResult m_result;
    // The system at work, as a position in the plan; m_next is the one after it.
    const ChecksumSystem* m_current = nullptr;
    std::size_t m_next = 0;
    std::size_t m_writing = 0;
    std::size_t m_filesDone = 0;
    std::size_t m_filesTotal = 0;
    bool m_indexChanged = false;
    bool m_started = false;
    bool m_cancelled = false;
    bool m_finished = false;
};

} // namespace RetroManager
