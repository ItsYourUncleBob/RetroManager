#include "Views/RetroServiceCommands.h"

#include "Views/RetroChecksumCommands.h"
#include "Views/RetroCommandRegistration.h"

#include <algorithm>
#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroSystem.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDObject.h"
#include "GDSelection.h"
#include "Hashing/HashGamesTypes.h"
#include "Identify/IdentifyTypes.h"
#include "Import/ImportCommandKind.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Path.h"
#include "Curation/TopListLocator.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroListFilterResultDialog.h"
#include "Views/RetroOptions.h"
#include "Tree/GDEProjectTree.h"

namespace RetroManager
{

using namespace GenericData;

RetroServiceCommands::RetroServiceCommands(GDEEditorApplication& editor) : m_editor(editor), m_jobs(editor)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    // No default chords: the user binds the ones wanted in the keymap.
    GDECommand* command = RetroCommandRegistration::Obtain(commands, std::string(ImportDataId), "Import Data",
                                                   "Import games and media from the sources of the project: add new games, update known ones, exclude the games no ROM source has");
    command->Bind(this, &RetroServiceCommands::ImportData, &RetroServiceCommands::CanImportData);
    command = RetroCommandRegistration::Obtain(commands, std::string(ImportNewGamesId), "Import New Games",
                                                   "Add the games of the sources that the system does not have yet; known games are not touched");
    command->Bind(this, &RetroServiceCommands::ImportNewGames, &RetroServiceCommands::CanImportNewGames);
    command = RetroCommandRegistration::Obtain(commands, std::string(PruneMissingGamesId), "Prune Missing Games",
                                                   "Exclude (IsIncluded off, nothing is deleted) the games of the system that no ROM source lists");
    command->Bind(this, &RetroServiceCommands::PruneMissingGames, &RetroServiceCommands::CanPruneMissingGames);
    command = RetroCommandRegistration::Obtain(commands, std::string(UpdateMetadataId), "Update Metadata",
                                                   "Resolve the media of the selected games (else the selected systems, else all) again from the metadata sources");
    command->Bind(this, &RetroServiceCommands::UpdateMetadata, &RetroServiceCommands::CanUpdateMetadata);
    command = RetroCommandRegistration::Obtain(commands, std::string(ImportGameIdsId), "Import Game IDs Only",
                                                   "Take the game id of each game from the game lists of the sources and change nothing else");
    command->Bind(this, &RetroServiceCommands::ImportGameIds, &RetroServiceCommands::CanImportGameIds);
    command = RetroCommandRegistration::Obtain(commands, std::string(HashGamesId), "Compute Hashes",
                                                   "Compute the CRC-32, MD5 and SHA-1 of the ROMs of the selected systems (else all) that have no MD5 yet; playlists (.m3u) are left out");
    command->Bind(this, &RetroServiceCommands::HashGames, &RetroServiceCommands::CanHashGames);
    command = RetroCommandRegistration::Obtain(commands, std::string(IdentifyGamesId), "Identify Games",
                                                   "Name the games of the selected systems (else all) from the DAT files of the project's Games Config, found by the hashes (compute hashes first)");
    command->Bind(this, &RetroServiceCommands::IdentifyGames, &RetroServiceCommands::CanIdentifyGames);
    command = RetroCommandRegistration::Obtain(commands, std::string(FilterByListFileId), "Filter By List File...",
                                                   "Keep the games of the selected system that a list file of top games names, in its order (the others are excluded); one undo step");
    command->Bind(this, &RetroServiceCommands::FilterByListFile, &RetroServiceCommands::CanFilterByListFile);
    m_jobs.ListFilterFinished.Connect(this, &RetroServiceCommands::OnListFilterFinished);

    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        tree->AddContextCommand(std::string(ImportNewGamesId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(PruneMissingGamesId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(UpdateMetadataId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(HashGamesId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(IdentifyGamesId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(FilterByListFileId), std::string(SystemClassName));
        tree->AddContextCommand(std::string(UpdateMetadataId), std::string(GameClassName));
    }
}

RetroServiceCommands::~RetroServiceCommands() = default;

void RetroServiceCommands::BuildMenu(GDEMenuModel& model) const
{
    model.AddSeparator();
    model.AddCommand(std::string(ImportDataId));
    model.AddCommand(std::string(UpdateMetadataId));
    model.AddCommand(std::string(ImportGameIdsId));
    model.AddCommand(std::string(RetroChecksumCommands::WriteChecksumsId));
    model.AddCommand(std::string(HashGamesId));
    model.AddCommand(std::string(IdentifyGamesId));
    model.AddCommand(std::string(FilterByListFileId));
}

bool RetroServiceCommands::CanRun() const
{
    return !m_jobs.IsBusy() && m_pruneDialog == nullptr && m_editor.Documents().Current() != nullptr && RetroSystemTableService::HasTable();
}

bool RetroServiceCommands::CanImportData() const
{
    return CanRun();
}

bool RetroServiceCommands::CanImportNewGames() const
{
    return CanRun() && TargetSystem() != nullptr;
}

bool RetroServiceCommands::CanPruneMissingGames() const
{
    return CanRun() && TargetSystem() != nullptr;
}

bool RetroServiceCommands::CanUpdateMetadata() const
{
    return CanRun();
}

bool RetroServiceCommands::CanImportGameIds() const
{
    return CanRun();
}

bool RetroServiceCommands::CanHashGames() const
{
    return CanRun();
}

bool RetroServiceCommands::CanIdentifyGames() const
{
    return CanRun();
}

bool RetroServiceCommands::CanFilterByListFile() const
{
    return CanRun() && TargetSystem() != nullptr && (m_listDialog == nullptr || !m_listDialog->IsWaiting()) && m_resultDialog == nullptr;
}

std::vector<RetroGame*> RetroServiceCommands::SelectedGames() const
{
    std::vector<RetroGame*> games;
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* game = dynamic_cast<RetroGame*>(object))
            games.push_back(game);
    }
    return games;
}

std::vector<RetroSystem*> RetroServiceCommands::SelectedSystems() const
{
    std::vector<RetroSystem*> systems;
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* system = dynamic_cast<RetroSystem*>(object))
            systems.push_back(system);
    }
    return systems;
}

RetroSystem* RetroServiceCommands::TargetSystem() const
{
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* system = dynamic_cast<RetroSystem*>(object))
            return system;
        if (auto* game = dynamic_cast<RetroGame*>(object))
        {
            if (auto* parent = dynamic_cast<RetroSystem*>(game->Owner()))
                return parent;
        }
    }
    return nullptr;
}

void RetroServiceCommands::ImportData()
{
    if (!CanImportData())
        return;
    // No question: an import changes the project in one undo step, and the old tool did not ask either.
    ImportRequest request;
    request.kind = ImportCommandKind::ImportData;
    m_jobs.StartImport(std::move(request), "Import Data");
}

void RetroServiceCommands::ImportNewGames()
{
    if (!CanImportNewGames())
        return;
    const RetroSystem* system = TargetSystem();
    ImportRequest request;
    request.kind = ImportCommandKind::ImportNewGames;
    request.systems.push_back(system->Id());
    m_jobs.StartImport(std::move(request), std::format("Import New Games ({})", system->Name()));
}

void RetroServiceCommands::PruneMissingGames()
{
    if (!CanPruneMissingGames())
        return;
    const RetroSystem* system = TargetSystem();
    m_pruneSystem = system->Id();
    m_pruneSystemName = system->Name();
    const std::string question = std::format(
        "Prune Missing Games will exclude the games of '{}' that no ROM source lists (their IsIncluded is turned off; nothing is deleted, and Undo "
        "brings them back).\n\nContinue?",
        m_pruneSystemName);
    m_pruneDialog = m_editor.Application().AddWindow(
        std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), "Prune Missing Games", GDEMessageIcon::Warning, question));
    m_pruneDialog->AddButton("Prune", GDEDialogResult::Yes, true);
    m_pruneDialog->AddButton("Cancel", GDEDialogResult::Cancel);
    m_pruneClosed = m_pruneDialog->Closed.Connect(this, &RetroServiceCommands::OnPruneAnswered);
    m_pruneDialog->Open();
}

void RetroServiceCommands::OnPruneAnswered(GDEDialogResult result)
{
    m_pruneDialog = nullptr;
    if (result != GDEDialogResult::Yes)
        return;
    StartPrune(m_pruneSystem, m_pruneSystemName);
}

void RetroServiceCommands::StartPrune(const UniqueId& system, const std::string& name)
{
    ImportRequest request;
    request.kind = ImportCommandKind::PruneMissingGames;
    request.systems.push_back(system);
    m_jobs.StartImport(std::move(request), std::format("Prune Missing Games ({})", name));
}

void RetroServiceCommands::UpdateMetadata()
{
    if (!CanUpdateMetadata())
        return;
    ImportRequest request;
    request.kind = ImportCommandKind::UpdateMetadata;
    std::string command = "Update Metadata";
    const std::vector<RetroGame*> games = SelectedGames();
    const std::vector<RetroSystem*> systems = SelectedSystems();
    if (!games.empty())
    {
        for (const RetroGame* game : games)
            request.games.push_back(game->Id());
        command += std::format(" ({} {})", games.size(), games.size() == 1 ? "game" : "games");
    }
    else if (!systems.empty())
    {
        for (const RetroSystem* system : systems)
            request.systems.push_back(system->Id());
        command += systems.size() == 1 ? std::format(" ({})", systems.front()->Name()) : std::format(" ({} systems)", systems.size());
    }
    m_jobs.StartImport(std::move(request), std::move(command));
}

void RetroServiceCommands::ImportGameIds()
{
    if (!CanImportGameIds())
        return;
    ImportRequest request;
    request.kind = ImportCommandKind::ImportGameIds;
    m_jobs.StartImport(std::move(request), "Import Game IDs Only");
}

void RetroServiceCommands::HashGames()
{
    if (!CanHashGames())
        return;
    HashGamesRequest request;
    std::string command = "Compute Hashes";
    std::vector<const RetroSystem*> systems;
    for (const RetroSystem* system : SelectedSystems())
        systems.push_back(system);
    if (systems.empty())
    {
        for (const RetroGame* game : SelectedGames())
        {
            const auto* parent = dynamic_cast<const RetroSystem*>(game->Owner());
            if (parent != nullptr && std::ranges::find(systems, parent) == systems.end())
                systems.push_back(parent);
        }
    }
    for (const RetroSystem* system : systems)
        request.systems.push_back(system->Id());
    if (systems.size() == 1)
        command += std::format(" ({})", systems.front()->Name());
    else if (systems.size() > 1)
        command += std::format(" ({} systems)", systems.size());
    m_jobs.StartHash(std::move(request), std::move(command));
}

void RetroServiceCommands::IdentifyGames()
{
    if (!CanIdentifyGames())
        return;
    // Without DAT files named there is nothing to read: say so in the log instead of opening a progress dialog for nothing.
    bool settingsSet = false;
    if (const GDItem* root = m_editor.Documents().Current()->Root())
    {
        for (const auto& games : root->Children())
        {
            if (dynamic_cast<const GamesData*>(games.get()) == nullptr)
                continue;
            for (const auto& child : games->Children())
            {
                const auto* config = dynamic_cast<const GamesConfig*>(child.get());
                if (config != nullptr && (!config->DatPaths().empty() || !config->LibretroDatabasePath().empty()))
                    settingsSet = true;
            }
        }
    }
    if (!settingsSet)
    {
        Log::Warning() << "Identify Games: no DAT files are named. Set DatPaths (DAT files or folders) or LibretroDatabasePath in the Games Config of the project.";
        return;
    }
    IdentifyRequest request;
    std::string command = "Identify Games";
    std::vector<const RetroSystem*> systems;
    for (const RetroSystem* system : SelectedSystems())
        systems.push_back(system);
    if (systems.empty())
    {
        for (const RetroGame* game : SelectedGames())
        {
            const auto* parent = dynamic_cast<const RetroSystem*>(game->Owner());
            if (parent != nullptr && std::ranges::find(systems, parent) == systems.end())
                systems.push_back(parent);
        }
    }
    for (const RetroSystem* system : systems)
        request.systems.push_back(system->Id());
    if (systems.size() == 1)
        command += std::format(" ({})", systems.front()->Name());
    else if (systems.size() > 1)
        command += std::format(" ({} systems)", systems.size());
    m_jobs.StartIdentify(std::move(request), std::move(command));
}

std::filesystem::path RetroServiceCommands::ListFileStart(const RetroSystem& system) const
{
    const std::filesystem::path folder = RetroOptions::TopListsFolderOf(m_editor);
    std::error_code ec;
    if (!folder.empty() && std::filesystem::is_directory(folder, ec))
    {
        const std::string id = system.System().empty() ? system.Name() : system.System();
        const RetroSystemInfo* info = RetroSystemTableService::HasTable() ? RetroSystemTableService::Table().Find(id) : nullptr;
        const std::filesystem::path list = TopListLocator::Find(folder, id, info != nullptr ? std::string_view(info->displayName) : std::string_view());
        return list.empty() ? folder : list;
    }
    if (const GDDocument* document = m_editor.Documents().Current(); document != nullptr && !document->Path().empty())
        return document->Path().parent_path();
    return {};
}

void RetroServiceCommands::FilterByListFile()
{
    if (!CanFilterByListFile())
        return;
    const RetroSystem* system = TargetSystem();
    m_filterSystem = system->Id();
    m_filterSystemName = system->Name();
    // The dialog object is kept for the next time (it is inside its own signal when a result arrives, so it cannot be dropped there).
    if (m_listDialog == nullptr)
    {
        m_listDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::OpenFile);
        m_listDialog->SetFilters({GDEFileDialog::Filter{"Text files", "txt"}, GDEFileDialog::Filter{"All files", "*"}});
        m_listDialog->Accepted.Connect(this, &RetroServiceCommands::OnListFileChosen);
    }
    m_listDialog->SetTitle(std::format("Filter {} By List File", m_filterSystemName));
    m_listDialog->SetStartDirectory(ListFileStart(*system));
    m_listDialog->Open(&m_editor.MainWindow());
}

void RetroServiceCommands::OnListFileChosen(const std::vector<std::filesystem::path>& paths)
{
    if (paths.empty())
        return;
    ListFilterRequest request;
    request.system = m_filterSystem;
    request.listFile = paths.front();
    m_jobs.StartListFilter(std::move(request), std::format("Filter By List File ({})", m_filterSystemName), m_useLaunchBox);
}

void RetroServiceCommands::OnListFilterFinished(const ListFilterResult& result)
{
    if (result.failed || result.cancelled)
        return;
    m_resultDialog = m_editor.Application().AddWindow(std::make_unique<RetroListFilterResultDialog>(m_editor.MainWindow(), result));
    m_resultClosed = m_resultDialog->Closed.Connect(this, &RetroServiceCommands::OnResultClosed);
    m_resultDialog->Open();
}

void RetroServiceCommands::OnResultClosed(GDEDialogResult result)
{
    (void)result;
    m_resultDialog = nullptr;
}

} // namespace RetroManager
