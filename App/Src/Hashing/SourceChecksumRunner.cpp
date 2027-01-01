#include "Hashing/SourceChecksumRunner.h"

#include <format>
#include <map>

#include "Hashing/ChecksumWriteTask.h"
#include "Hashing/RomIndexLocation.h"
#include "Hashing/SourceChecksumLook.h"
#include "Sources/ShareFolder.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

SourceChecksumRunner::SourceChecksumRunner(GDWorkerPool& pool, std::shared_ptr<const ChecksumPlan> plan, std::set<std::string> systems,
                                           std::filesystem::path projectFolder)
    : m_pool(pool), m_plan(std::move(plan)), m_systems(std::move(systems))
{
    m_result.sourceName = m_plan->source.name;
    if (!projectFolder.empty())
        m_indexFile = RomIndexLocation(false).ForFolderSource(m_plan->source.location, projectFolder, m_plan->source.id.ToString()).file;
    m_writes.TaskFinished.Connect(this, &SourceChecksumRunner::OnWritten);
}

SourceChecksumRunner::~SourceChecksumRunner()
{
    for (auto& batch : m_batches)
        batch->Cancel();
}

void SourceChecksumRunner::Problem(std::string message)
{
    m_result.problems.push_back(ImportProblem{m_plan->source.name, m_current != nullptr ? m_current->folderName : std::string(), std::move(message)});
}

void SourceChecksumRunner::Report()
{
    ImportProgress progress;
    progress.phase = ImportProgress::Phase::Reading;
    progress.label = m_current != nullptr ? std::format("Hashing {}", m_current->folderName) : std::string("Hashing ROM files");
    progress.done = m_filesDone;
    progress.total = m_filesTotal;
    ProgressChanged.Emit(progress);
}

void SourceChecksumRunner::Start()
{
    if (m_started)
        return;
    m_started = true;
    for (const ChecksumSystem& system : m_plan->systems)
    {
        if (m_systems.contains(system.folderName))
            m_filesTotal += system.requests.size();
    }
    const std::string refusal = SourceChecksumLook::Refusal(m_plan->source);
    if (!refusal.empty())
    {
        Problem(refusal);
        Finish();
        return;
    }
    auto folder = ShareFolder::Open(m_plan->source.location);
    if (!folder)
    {
        Problem(folder.error().ToString());
        Finish();
        return;
    }
    m_source = std::shared_ptr<const ShareFolder>(std::move(*folder));
    if (!m_indexFile.empty())
    {
        std::string warning;
        m_index = RomIndex::LoadOrEmpty(m_indexFile, warning);
        if (!warning.empty())
            Problem(warning);
    }
    Next();
}

void SourceChecksumRunner::Cancel()
{
    if (m_finished)
        return;
    m_cancelled = true;
    // A write that has been handed to the pool is left to finish, so that its list is reported.
    for (auto& batch : m_batches)
        batch->Cancel();
}

void SourceChecksumRunner::Next()
{
    m_current = nullptr;
    while (!m_cancelled && m_next < m_plan->systems.size())
    {
        const ChecksumSystem& system = m_plan->systems[m_next++];
        if (system.wanted.empty() || !m_systems.contains(system.folderName))
            continue;
        m_current = &system;
        RomHashBatch::Options options;
        options.index = &m_index;
        options.indexFile = m_indexFile;
        m_batches.push_back(std::make_unique<RomHashBatch>(m_pool, m_source, system.requests, options));
        RomHashBatch& batch = *m_batches.back();
        batch.FileDone.Connect(this, &SourceChecksumRunner::OnFileDone);
        batch.Finished.Connect(this, &SourceChecksumRunner::OnBatchFinished);
        Report();
        batch.Start();
        return;
    }
    Finish();
}

void SourceChecksumRunner::OnFileDone(const RomHashOutcome& outcome)
{
    if (outcome.status != RomHashOutcome::Status::Cancelled)
        ++m_filesDone;
    Report();
}

void SourceChecksumRunner::OnBatchFinished()
{
    const RomHashBatch& batch = *m_batches.back();
    if (!batch.IndexSaveError().empty())
        Problem(batch.IndexSaveError());
    std::map<std::string, const HashResult*> hashes;
    for (const RomHashOutcome& outcome : batch.Outcomes())
    {
        if (outcome.status == RomHashOutcome::Status::Failed)
            Problem(std::format("{}: {}", outcome.request.sharePath, outcome.error));
        else if (outcome.status != RomHashOutcome::Status::Hashed && outcome.status != RomHashOutcome::Status::FromIndex)
            continue;
        else if (!outcome.result.problem.empty())
        {
            // The hashes of a damaged zip are those of the file, not of its content: not written, and not remembered.
            Problem(std::format("{}: not filled, {}", outcome.request.sharePath, outcome.result.problem));
            m_indexChanged = m_index.Remove(outcome.request.key) || m_indexChanged;
        }
        else
            hashes.emplace(outcome.request.key, &outcome.result.hashes);
    }
    if (m_cancelled)
    {
        Finish();
        return;
    }
    std::vector<GameListHashFill> fills;
    for (const ChecksumWanted& wanted : m_current->wanted)
    {
        const auto found = hashes.find(wanted.key);
        if (found == hashes.end())
            continue;
        GameListHashFill fill;
        fill.game = wanted.game;
        if (wanted.needsCrc32)
            fill.crc32 = StringUtil::ToUpperAscii(found->second->crc32);
        if (wanted.needsMd5)
            fill.md5 = StringUtil::ToUpperAscii(found->second->md5);
        fills.push_back(std::move(fill));
    }
    if (fills.empty())
    {
        Next();
        return;
    }
    m_writing = fills.size();
    m_pool.Submit(std::make_unique<ChecksumWriteTask>(m_current->listFile, m_current->listBytes, std::move(fills)), &m_writes);
}

void SourceChecksumRunner::OnWritten(GDWorkerTask& task)
{
    const auto& write = static_cast<const ChecksumWriteTask&>(task);
    if (task.GetState() == GDWorkerTask::State::Failed)
        Problem("writing gamelist.xml failed: " + task.FailureMessage());
    else if (!write.Outcome())
        Problem(write.Outcome().error().ToString());
    else
        m_result.written.push_back(ChecksumWritten{m_current->folderName, m_writing, *write.Outcome()});
    Next();
}

void SourceChecksumRunner::Finish()
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_indexChanged && !m_indexFile.empty())
    {
        if (const std::expected<void, Error> saved = m_index.Save(m_indexFile); !saved)
            Problem(saved.error().ToString());
    }
    m_result.cancelled = m_cancelled;
    Finished.Emit(m_result);
}

} // namespace RetroManager
