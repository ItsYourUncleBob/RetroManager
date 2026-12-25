#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Signals.h"
#include "UniqueId.h"
#include "Views/Jobs/RetroJobController.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEMenuModel;
class GDEMessageDialog;
} // namespace GenericData

namespace RetroManager
{

class RetroGame;
class RetroSystem;

// The commands that run the import and hash services as jobs (see RetroJobController): Retro.ImportData, Retro.ImportNewGames,
// Retro.PruneMissingGames, Retro.UpdateMetadata, Retro.ImportGameIds, Retro.HashGames and Retro.IdentifyGames.
//
// Where they act is the tree selection: Import Data and Import Game IDs always work on the whole project. Import New Games and Prune
// Missing Games work on one system (the selected system, or the system of the selected game). Update Metadata works on the selected
// games, else on the selected systems, else on the whole project; Compute Hashes and Identify Games on the selected systems (or the systems of the
// selected games), else on the whole project. The commands are in the "Collection" menu (the project-wide ones) and in the project tree's
// context menu: the per-system ones on a RetroSystem, Update Metadata also on a RetroGame. (The library's context-command entry is
// offered for one selected item only, so several selected games are reached through the Collection menu.)
//
// All are disabled while a job runs or no project is open.
class RetroServiceCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view ImportDataId = "Retro.ImportData";
    static constexpr std::string_view ImportNewGamesId = "Retro.ImportNewGames";
    static constexpr std::string_view PruneMissingGamesId = "Retro.PruneMissingGames";
    static constexpr std::string_view UpdateMetadataId = "Retro.UpdateMetadata";
    static constexpr std::string_view ImportGameIdsId = "Retro.ImportGameIds";
    static constexpr std::string_view HashGamesId = "Retro.HashGames";
    static constexpr std::string_view IdentifyGamesId = "Retro.IdentifyGames";
    static constexpr std::string_view SystemClassName = "RetroSystem";
    static constexpr std::string_view GameClassName = "RetroGame";

    // Registers the commands and the project tree's context entries.
    explicit RetroServiceCommands(GenericData::GDEEditorApplication& editor);
    ~RetroServiceCommands() override;
    RetroServiceCommands(const RetroServiceCommands&) = delete;
    RetroServiceCommands& operator=(const RetroServiceCommands&) = delete;

    RetroJobController& Jobs() { return m_jobs; }

    // The project-wide entries of the "Collection" menu.
    void BuildMenu(GenericData::GDEMenuModel& model) const;

    void ImportData();
    void ImportNewGames();
    // Asks first (it excludes games); the job starts when the question is answered Yes.
    void PruneMissingGames();
    void UpdateMetadata();
    void ImportGameIds();
    void HashGames();
    // Needs DatPaths or LibretroDatabasePath in the Games Config; says so in the log (and starts nothing) when neither is set.
    void IdentifyGames();

    bool CanImportData() const;
    bool CanImportNewGames() const;
    bool CanPruneMissingGames() const;
    bool CanUpdateMetadata() const;
    bool CanImportGameIds() const;
    bool CanHashGames() const;
    bool CanIdentifyGames() const;

    // The open question of Prune Missing Games, or null.
    GenericData::GDEMessageDialog* PruneDialog() const { return m_pruneDialog; }

private:
    bool CanRun() const;
    // The system a per-system command works on, or null.
    RetroSystem* TargetSystem() const;
    std::vector<RetroGame*> SelectedGames() const;
    std::vector<RetroSystem*> SelectedSystems() const;
    void OnPruneAnswered(GenericData::GDEDialogResult result);
    void StartPrune(const GenericData::UniqueId& system, const std::string& name);

    GenericData::GDEEditorApplication& m_editor;
    RetroJobController m_jobs;
    GenericData::GDEMessageDialog* m_pruneDialog = nullptr;
    GenericData::UniqueId m_pruneSystem;
    std::string m_pruneSystemName;
    GenericData::Connection m_pruneClosed;
};

} // namespace RetroManager
