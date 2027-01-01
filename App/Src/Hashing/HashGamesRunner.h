#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDTaskGroup.h"
#include "GDWorkerPool.h"
#include "Hashing/HashGamesPrepareTask.h"
#include "Hashing/HashGamesTypes.h"
#include "Hashing/RomHashBatch.h"
#include "Hashing/RomIndex.h"
#include "Import/ImportProgress.h"
#include "Import/ImportSourceSet.h"
#include "Signals.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Hashes the ROMs of the games that have a ROM in a source but no MD5 yet (playlists, .m3u, are left out), and writes the hashes (CRC-32,
// MD5 and SHA-1, each where the game has none) into the games in ONE transaction. Separate from importing: an import never hashes. UI-free; main thread only, except what the pool does.
//
// Start takes the snapshot (main thread), a worker asks each source about the files, one RomHashBatch per source hashes them (the ROM index
// at the place RomIndexLocation chooses answers what it knows, and is saved when a batch ends), and when all are done the hashes are
// applied. A hash that a game already has (from a gamelist) is kept. Cancel leaves the project unchanged. Arcade systems are not hashed.
// The pool and queue, the document and the stack must outlive the runner.
class HashGamesRunner : public GenericData::SignalReceiver
{
public:
    HashGamesRunner(GenericData::GDWorkerPool& pool, GenericData::GDDocument& document, GenericData::GDCommandStack& stack, HashGamesRequest request,
                    const RetroSystemTable& table);
    ~HashGamesRunner() override;
    HashGamesRunner(const HashGamesRunner&) = delete;
    HashGamesRunner& operator=(const HashGamesRunner&) = delete;

    void Start();
    void Cancel();
    bool IsRunning() const { return m_started && !m_finished; }
    bool IsFinished() const { return m_finished; }
    const ImportProgress& Progress() const { return m_progress; }
    const HashGamesResult& Result() const { return m_result; }

    GenericData::Signal<const ImportProgress&> ProgressChanged;
    GenericData::Signal<const HashGamesResult&> Finished;

private:
    struct SourceRun
    {
        std::size_t sourceIndex = 0;
        std::shared_ptr<const FileSource> source;
        std::unique_ptr<RomIndex> index;
        std::unique_ptr<RomHashBatch> batch;
        std::unordered_map<std::string, std::vector<GenericData::UniqueId>> gamesByKey;
        std::vector<RomHashRequest> requests;
    };

    void OnPrepared(GenericData::GDWorkerTask& task);
    void OnPrepareDone();
    void OnBatchFinished();
    void Apply();
    void Finish();
    void Report(std::string label, std::size_t done, std::size_t total);

    GenericData::GDWorkerPool& m_pool;
    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    HashGamesRequest m_request;
    const RetroSystemTable& m_table;

    std::vector<ImportSourceInfo> m_sources;
    std::unique_ptr<ImportSourceSet> m_sourceSet;
    std::vector<std::unique_ptr<SourceRun>> m_runs;
    GenericData::GDTaskGroup m_group;
    ImportProgress m_progress;
    HashGamesResult m_result;
    std::size_t m_batchesRunning = 0;
    std::size_t m_filesDone = 0;
    std::size_t m_filesTotal = 0;
    bool m_started = false;
    bool m_finished = false;
    bool m_cancelled = false;
};

} // namespace RetroManager
