#include "Hashing/HashGamesRunner.h"

#include <format>
#include <set>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Hashing/RomHasher.h"
#include "Hashing/RomIndexLocation.h"
#include "Import/ImportSnapshotBuilder.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

template <class T>
T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    return nullptr;
}

} // namespace

HashGamesRunner::HashGamesRunner(GDWorkerPool& pool, GDDocument& document, GDCommandStack& stack, HashGamesRequest request, const RetroSystemTable& table)
    : m_pool(pool), m_document(document), m_stack(stack), m_request(std::move(request)), m_table(table)
{
    m_group.TaskFinished.Connect(this, &HashGamesRunner::OnPrepared);
    m_group.AllFinished.Connect(this, &HashGamesRunner::OnPrepareDone);
}

HashGamesRunner::~HashGamesRunner()
{
    m_group.Cancel();
    for (auto& run : m_runs)
    {
        if (run->batch)
            run->batch->Cancel();
    }
}

void HashGamesRunner::Report(std::string label, std::size_t done, std::size_t total)
{
    m_progress.phase = ImportProgress::Phase::Reading;
    m_progress.label = std::move(label);
    m_progress.done = done;
    m_progress.total = total;
    ProgressChanged.Emit(m_progress);
}

void HashGamesRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    const GDItem* root = m_document.Root();
    const GamesData* games = root != nullptr ? FindChild<GamesData>(*root) : nullptr;
    const RetroSystems* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    if (systems == nullptr)
    {
        m_result.failed = true;
        m_result.error = "the project has no systems";
        Finish();
        return;
    }
    m_sources = ImportSnapshotBuilder::SourcesOf(m_document);
    m_sourceSet = std::make_unique<ImportSourceSet>(m_sources);
    const std::set<UniqueId> wanted(m_request.systems.begin(), m_request.systems.end());
    std::vector<std::vector<HashGameItem>> bySource(m_sources.size());
    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr || (!wanted.empty() && !wanted.contains(system->Id())))
            continue;
        const RetroSystemInfo* info = m_table.Find(system->System().empty() ? system->Name() : system->System());
        if (info != nullptr && !RomHasher::ShouldHash(*info))
            continue;
        for (const auto& gameChild : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
            if (game == nullptr || game->RomPath().empty())
                continue;
            // MD5 is enough to identify a game: a file whose MD5 is known is not read again.
            if (!game->Md5().empty())
                continue;
            std::size_t sourceIndex = m_sources.size();
            for (std::size_t i = 0; i < m_sources.size(); ++i)
            {
                if (m_sources[i].id == game->SourceForRomRef().id)
                    sourceIndex = i;
            }
            if (sourceIndex == m_sources.size())
                continue; // the ROM does not come from a source
            if (StringUtil::ToLowerAscii(game->RomPath()).ends_with(".m3u"))
            {
                ++m_result.playlistsSkipped; // the hash of the small text file identifies nothing
                continue;
            }
            bySource[sourceIndex].push_back(HashGameItem{game->Id(), sourceIndex, system->Name(), game->RomPath(), false});
            ++m_result.gamesWanted;
        }
    }
    for (std::size_t i = 0; i < bySource.size(); ++i)
    {
        if (bySource[i].empty())
            continue;
        std::shared_ptr<const FileSource> source = m_sourceSet->Get(i);
        if (!source)
        {
            m_result.problems.push_back(ImportProblem{m_sources[i].name, {}, m_sourceSet->Problem(i)});
            continue;
        }
        m_pool.Submit(std::make_unique<HashGamesPrepareTask>(i, m_sources[i].name, std::move(source), std::move(bySource[i])), &m_group);
    }
    Report("Looking at the ROM files", 0, m_group.SubmittedCount());
    if (m_group.SubmittedCount() == 0)
        OnPrepareDone();
}

void HashGamesRunner::Cancel()
{
    m_cancelled = true;
    m_group.Cancel();
    for (auto& run : m_runs)
    {
        if (run->batch)
            run->batch->Cancel();
    }
}

void HashGamesRunner::OnPrepared(GDWorkerTask& task)
{
    auto& prepare = static_cast<HashGamesPrepareTask&>(task);
    for (ImportProblem& problem : prepare.Problems())
        m_result.problems.push_back(std::move(problem));
    if (task.GetState() != GDWorkerTask::State::Succeeded || prepare.Requests().empty())
        return;
    auto run = std::make_unique<SourceRun>();
    run->sourceIndex = prepare.SourceIndex();
    run->source = m_sourceSet->Get(run->sourceIndex);
    run->requests = std::move(prepare.Requests());
    run->gamesByKey = std::move(prepare.GamesByKey());
    m_runs.push_back(std::move(run));
}

void HashGamesRunner::OnPrepareDone()
{
    if (m_finished)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    const std::filesystem::path projectFolder = m_document.Path().parent_path();
    for (auto& run : m_runs)
    {
        const ImportSourceInfo& info = m_sources[run->sourceIndex];
        // A source marked NeverWriteIntoSource is not even probed (the probe creates a file).
        const RomIndexLocation location(m_request.mayWriteIntoSource && !info.neverWriteIntoSource);
        const std::string id = info.id.ToString();
        const RomIndexLocation::Choice choice = info.isImage ? location.ForImageSource(projectFolder, id) : location.ForFolderSource(info.location, projectFolder, id);
        std::string warning;
        run->index = std::make_unique<RomIndex>(RomIndex::LoadOrEmpty(choice.file, warning));
        if (!warning.empty())
            m_result.problems.push_back(ImportProblem{info.name, {}, warning});
        RomHashBatch::Options options;
        options.index = run->index.get();
        options.indexFile = choice.file;
        m_filesTotal += run->requests.size();
        run->batch = std::make_unique<RomHashBatch>(m_pool, run->source, run->requests, options);
        run->batch->Finished.Connect(this, &HashGamesRunner::OnBatchFinished);
        ++m_batchesRunning;
    }
    if (m_runs.empty())
    {
        Apply();
        return;
    }
    Report("Hashing ROM files", 0, m_filesTotal);
    // Start after all are connected: a batch whose files are all in the index finishes from inside Start.
    for (auto& run : m_runs)
        run->batch->Start();
}

void HashGamesRunner::OnBatchFinished()
{
    if (m_batchesRunning > 0)
        --m_batchesRunning;
    std::size_t done = 0;
    for (const auto& run : m_runs)
        done += run->batch->Progress().filesDone;
    Report("Hashing ROM files", done, m_filesTotal);
    if (m_batchesRunning != 0)
        return;
    if (m_cancelled)
    {
        m_result.cancelled = true;
        Finish();
        return;
    }
    Apply();
}

void HashGamesRunner::Apply()
{
    GDTransaction transaction(m_stack, "Hash Games");
    std::set<UniqueId> updated;
    for (const auto& run : m_runs)
    {
        for (const RomHashOutcome& outcome : run->batch->Outcomes())
        {
            if (outcome.status == RomHashOutcome::Status::Failed)
            {
                ++m_result.filesFailed;
                m_result.problems.push_back(ImportProblem{m_sources[run->sourceIndex].name, {}, std::format("{}: {}", outcome.request.sharePath, outcome.error)});
                continue;
            }
            if (outcome.status != RomHashOutcome::Status::Hashed && outcome.status != RomHashOutcome::Status::FromIndex)
                continue;
            if (outcome.status == RomHashOutcome::Status::Hashed)
                ++m_result.filesHashed;
            else
                ++m_result.filesFromIndex;
            if (!outcome.result.problem.empty())
                m_result.problems.push_back(ImportProblem{m_sources[run->sourceIndex].name, {}, std::format("{}: {}", outcome.request.sharePath, outcome.result.problem)});
            const auto games = run->gamesByKey.find(outcome.request.key);
            if (games == run->gamesByKey.end())
                continue;
            for (const UniqueId gameId : games->second)
            {
                auto* game = dynamic_cast<RetroGame*>(m_document.Find(gameId));
                if (game == nullptr)
                {
                    ++m_result.skipped;
                    continue;
                }
                const GenericData::HashResult& hashes = outcome.result.hashes;
                const struct
                {
                    const char* property;
                    const std::string* value;
                    bool isEmpty;
                } fields[] = {{"Crc32", &hashes.crc32, game->Crc32().empty()}, {"Md5", &hashes.md5, game->Md5().empty()}, {"Sha1", &hashes.sha1, game->Sha1().empty()}};
                for (const auto& field : fields)
                {
                    if (!field.isEmpty || field.value->empty())
                        continue;
                    auto set = GDSetPropertyCommand::Create(*game, field.property, Value::From(*field.value));
                    if (!set)
                    {
                        ++m_result.skipped;
                        continue;
                    }
                    transaction.Execute(std::move(*set));
                    ++m_result.valuesSet;
                    updated.insert(gameId);
                }
            }
        }
    }
    transaction.Commit();
    m_result.gamesUpdated = updated.size();
    Finish();
}

void HashGamesRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    m_progress.phase = ImportProgress::Phase::Done;
    m_progress.label = m_result.SummaryText();
    ProgressChanged.Emit(m_progress);
    Finished.Emit(m_result);
}

} // namespace RetroManager
