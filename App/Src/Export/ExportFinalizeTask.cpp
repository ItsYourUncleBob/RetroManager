#include "Export/ExportFinalizeTask.h"

#include <format>
#include <fstream>
#include <system_error>

#include "Export/ExportFileTimes.h"
#include "Export/ExportPathRules.h"
#include "Export/StagedFile.h"
#include "Path.h"

namespace RetroManager
{

namespace fs = std::filesystem;

void ExportFinalizeTask::Fail(std::string path, std::string message)
{
    m_result.failures.push_back({std::move(path), std::move(message)});
}

void ExportFinalizeTask::Run()
{
    const ExportRunPlan& plan = *m_state->plan;
    if (!m_state->cancelled.load())
    {
        RemoveFiles();
        WriteGameLists();
        CleanFolders();
    }
    if (m_copyPhaseComplete && !m_state->cancelled.load())
        m_manifest.ClearPending();
    if (const std::expected<void, GenericData::Error> saved = m_manifest.Save(plan.root); !saved)
        Fail("the manifest", "cannot be saved (" + saved.error().ToString() + "); files that were written are not recorded and will be reported as in the way by the next export");
}

void ExportFinalizeTask::RemoveFiles()
{
    const ExportRunPlan& plan = *m_state->plan;
    for (const ExportRunPlanItem& item : plan.items)
    {
        if (item.action == ExportAction::Forget)
        {
            m_manifest.Erase(item.path);
            ++m_result.forgotten;
            continue;
        }
        if (item.action != ExportAction::Remove)
            continue;
        const ExportManifestFile* recorded = m_manifest.Find(item.path);
        const fs::path native = ExportPathRules::ToNative(plan.root, item.path);
        std::error_code ec;
        const fs::file_status status = fs::symlink_status(native, ec);
        if (ec || status.type() == fs::file_type::not_found)
        {
            m_manifest.Erase(item.path);
            ++m_result.forgotten;
            continue;
        }
        // Still as it was written? (The plan looked a while ago.)
        const std::uintmax_t size = status.type() == fs::file_type::regular ? fs::file_size(native, ec) : 0;
        const std::int64_t time = ExportFileTimes::Of(native).value_or(0);
        if (status.type() != fs::file_type::regular || recorded == nullptr || size != recorded->size || !ExportFileTimes::Match(time, recorded->time))
        {
            m_manifest.Erase(item.path);
            ++m_result.forgotten;
            ExportProblem problem;
            problem.kind = ExportProblemKind::ChangedAtDestination;
            problem.path = item.path;
            problem.message = "changed since it was written: kept, and no longer tracked";
            m_result.problems.push_back(std::move(problem));
            continue;
        }
        fs::remove(native, ec);
        if (ec)
        {
            Fail(item.path, "cannot delete: " + ec.message());
            continue;
        }
        m_manifest.Erase(item.path);
        ++m_result.removed;
        m_result.bytesRemoved += item.size;
        m_result.removedFiles.push_back({item.system, item.game, item.path, item.size});
        m_touchedFolders.insert(ExportPathRules::Parent(item.path));
    }
}

void ExportFinalizeTask::WriteGameLists()
{
    for (const ExportGameListWork& work : m_state->plan->gameLists)
    {
        if (work.action == ExportAction::Keep)
        {
            ++m_result.gameListsKept;
            continue;
        }
        if (work.action != ExportAction::Add && work.action != ExportAction::Replace)
            continue;
        WriteGameList(work);
    }
}

void ExportFinalizeTask::WriteGameList(const ExportGameListWork& work)
{
    const ExportRunPlan& plan = *m_state->plan;
    const fs::path list = ExportPathRules::ToNative(plan.root, work.path);
    std::error_code ec;
    const bool exists = fs::exists(fs::symlink_status(list, ec));
    if (work.action == ExportAction::Add && exists)
    {
        Fail(work.path, "a game list appeared while exporting; it was not overwritten");
        return;
    }
    if (work.action == ExportAction::Replace)
    {
        const std::uintmax_t size = exists ? fs::file_size(list, ec) : 0;
        const std::int64_t time = exists ? ExportFileTimes::Of(list).value_or(0) : 0;
        if (!exists || size != work.existingSize || !ExportFileTimes::Match(time, work.existingTime))
        {
            Fail(work.path, "the game list changed after the plan was made; it was not overwritten (export again)");
            return;
        }
    }
    fs::create_directories(list.parent_path(), ec);
    if (ec)
    {
        Fail(work.path, "cannot create the folder: " + ec.message());
        return;
    }
    if (work.action == ExportAction::Replace && !work.backupPath.empty())
    {
        const fs::path backup = ExportPathRules::ToNative(plan.root, work.backupPath);
        const fs::path staged = StagedFile::TemporaryPathFor(backup);
        fs::copy_file(list, staged, fs::copy_options::overwrite_existing, ec);
        if (!ec)
            fs::rename(staged, backup, ec);
        if (ec)
        {
            std::error_code ignored;
            fs::remove(staged, ignored);
            Fail(work.path, "cannot make the backup '" + work.backupPath + "': " + ec.message() + "; the game list was not changed");
            return;
        }
        ExportManifestFile recorded;
        recorded.path = work.backupPath;
        recorded.role = ExportFileRole::Backup;
        recorded.system = work.system;
        recorded.origin.generated = true;
        recorded.size = fs::file_size(backup, ec);
        recorded.time = ExportFileTimes::Of(backup).value_or(0);
        m_manifest.Set(std::move(recorded));
    }
    const fs::path staged = StagedFile::TemporaryPathFor(list);
    {
        std::ofstream stream(staged, std::ios::binary | std::ios::trunc);
        stream.write(work.text.data(), static_cast<std::streamsize>(work.text.size()));
        stream.close();
        if (!stream)
        {
            std::error_code ignored;
            fs::remove(staged, ignored);
            Fail(work.path, "cannot write the game list (disk full?); it was not changed");
            return;
        }
    }
    fs::rename(staged, list, ec);
    if (ec)
    {
        std::error_code ignored;
        fs::remove(staged, ignored);
        Fail(work.path, "cannot replace the game list: " + ec.message());
        return;
    }
    ExportManifestFile recorded;
    recorded.path = work.path;
    recorded.role = ExportFileRole::GameList;
    recorded.system = work.system;
    recorded.origin.generated = true;
    recorded.size = fs::file_size(list, ec);
    recorded.time = ExportFileTimes::Of(list).value_or(0);
    m_manifest.Set(std::move(recorded));
    ++m_result.gameListsWritten;
    m_result.entriesAdded += work.entriesAdded;
    m_result.entriesUpdated += work.entriesUpdated;
    m_result.entriesRemoved += work.entriesRemoved;
}

void ExportFinalizeTask::CleanFolders()
{
    const fs::path root = m_state->plan->root;
    for (const std::string& start : m_touchedFolders)
    {
        std::string folder = start;
        while (!folder.empty() && folder != "roms" && folder != "bios")
        {
            std::error_code ec;
            if (!fs::remove(ExportPathRules::ToNative(root, folder), ec) || ec)
                break;
            folder = ExportPathRules::Parent(folder);
        }
    }
}

} // namespace RetroManager
