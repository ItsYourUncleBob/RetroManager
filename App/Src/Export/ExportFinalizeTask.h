#pragma once

#include <memory>
#include <set>
#include <string>

#include "Export/ExportExecutorState.h"
#include "Export/ExportFinalizeResult.h"
#include "Export/ExportManifest.h"
#include "GDWorkerTask.h"

namespace RetroManager
{

// The last step of an export, on a worker: removes the files the plan removes (only still as they were written), deletes the folders that
// became empty, writes the game lists (a backup of the one that is there first), and saves the manifest. When the export was cancelled it
// only saves the manifest. The manifest goes in and comes back changed.
class ExportFinalizeTask : public GenericData::GDWorkerTask
{
public:
    // `copyPhaseComplete`: every copy ran (not cancelled); only then are the pending marks cleared.
    ExportFinalizeTask(std::shared_ptr<ExportExecutorState> state, ExportManifest manifest, bool copyPhaseComplete)
        : m_state(std::move(state)), m_manifest(std::move(manifest)), m_copyPhaseComplete(copyPhaseComplete)
    {
    }

    void Run() override;

    [[nodiscard]] ExportManifest& Manifest() { return m_manifest; }
    [[nodiscard]] ExportFinalizeResult& Result() { return m_result; }

private:
    void RemoveFiles();
    void WriteGameLists();
    void WriteGameList(const ExportGameListWork& work);
    void CleanFolders();
    void Fail(std::string path, std::string message);

    std::shared_ptr<ExportExecutorState> m_state;
    ExportManifest m_manifest;
    bool m_copyPhaseComplete;
    ExportFinalizeResult m_result;
    std::set<std::string> m_touchedFolders;
};

} // namespace RetroManager
