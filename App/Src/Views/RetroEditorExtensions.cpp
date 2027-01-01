#include "Views/RetroEditorExtensions.h"

#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Docking/GDEDockLayout.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDFileOpener.h"
#include "GDWindowsFileOpener.h"
#include "GDItem.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "JsonValue.h"
#include "Models/GDETreeModel.h"
#include "Application/GDEUserSettings.h"
#include "Tree/GDEProjectTree.h"
#include "Data/Games/RetroTreeColumns.h"
#include "Systems/RetroSystemAdder.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/ImageBrowser/RetroImageBrowserHost.h"
#include "Views/RetroAddSystemsDialog.h"
#include "Views/RetroBulkCommands.h"
#include "Views/RetroChecksumCommands.h"
#include "Views/RetroExportCommands.h"
#include "Views/RetroGamesTablePanel.h"
#include "Views/RetroMediaPanel.h"
#include "Views/RetroMissingMediaDecorator.h"
#include "Views/RetroHelpCommands.h"
#include "Views/RetroLegacyImportCommands.h"
#include "Views/RetroMixCommands.h"
#include "Views/RetroMixEditorPanel.h"
#include "Views/RetroOptions.h"
#include "Views/RetroScrapeCommands.h"
#include "Views/RetroUserEditCompanions.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

RetroEditorExtensions::RetroEditorExtensions(GDEEditorApplication& editor) : m_editor(editor)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    GDECommand* command = commands.Find(AddSystemsCommandId);
    if (command == nullptr)
    {
        command = commands.Register(std::string(AddSystemsCommandId), "Add &Systems...");
        command->SetDescription("Add systems of the system table to the project");
    }
    command->Bind(this, &RetroEditorExtensions::AddSystems, &RetroEditorExtensions::CanAddSystems);
    GDECommand* hide = commands.Find(HideExcludedCommandId);
    if (hide == nullptr)
    {
        hide = commands.Register(std::string(HideExcludedCommandId), "Hide Excluded");
        hide->SetCheckable(true);
        hide->SetDescription("Hide the systems and games that are not included");
    }
    hide->Bind(this, &RetroEditorExtensions::ToggleHideExcluded, nullptr, &RetroEditorExtensions::HidesExcluded);
    RetroOptions::AddPage(editor);
    // A text value of a game the user types in the property panel or the games table becomes the user's (origin User) in the same undo step.
    m_fileOpener = s_openerFactory != nullptr ? s_openerFactory() : MakePlatformFileOpener();
    m_userEdits = std::make_unique<RetroUserEditCompanions>();
    editor.Stack().SetEditCompanions(m_userEdits.get());
    m_services = std::make_unique<RetroServiceCommands>(editor);
    m_legacy = std::make_unique<RetroLegacyImportCommands>(editor);
    m_help = std::make_unique<RetroHelpCommands>(editor);
    m_checksums = std::make_unique<RetroChecksumCommands>(editor, *m_services);
    m_bulk = std::make_unique<RetroBulkCommands>(editor, *m_services);
    m_export = std::make_unique<RetroExportCommands>(editor, *m_services);
    m_scrape = std::make_unique<RetroScrapeCommands>(editor, *m_services);
    m_mix = std::make_unique<RetroMixCommands>(editor, *m_services, *m_scrape);
    m_badges = std::make_unique<RetroMissingMediaDecorator>(editor, *m_scrape);
    m_browser = std::make_unique<RetroImageBrowserHost>(editor);
    // The games table: a tab next to the library's Table panel. Fixed (not closeable): the layout always has it. A panel left by an earlier
    // installation (the extensions were released, the editor lives on) is replaced.
    if (editor.Layout().FindPanel(RetroGamesTablePanel::PanelId) != nullptr)
        editor.RemovePanel(RetroGamesTablePanel::PanelId);
    auto gamesPanel = std::make_unique<RetroGamesTablePanel>(editor.Documents(), editor.Selection(), editor.Stack());
    m_gamesPanel = gamesPanel.get();
    // Not the front tab: the Output panel stays in front at start-up, as before the panel existed.
    editor.AddDynamicPanel(std::string(RetroGamesTablePanel::PanelId), std::string(RetroGamesTablePanel::PanelKind), "Games", std::move(gamesPanel), "game", false,
                           std::string(GDEEditorApplication::TablePanelId), GDEDockDropWhere::IntoTabs, 0.0f, false);
    // The media of the selected game or system: a tab next to the Games tab, also fixed.
    if (editor.Layout().FindPanel(RetroMediaPanel::PanelId) != nullptr)
        editor.RemovePanel(RetroMediaPanel::PanelId);
    auto mediaPanel = std::make_unique<RetroMediaPanel>(editor, *m_scrape);
    m_mediaPanel = mediaPanel.get();
    m_mediaPanel->SetFileOpener(m_fileOpener.get());
    editor.AddDynamicPanel(std::string(RetroMediaPanel::PanelId), std::string(RetroMediaPanel::PanelKind), "Media", std::move(mediaPanel), "mix_image", false,
                           std::string(RetroGamesTablePanel::PanelId), GDEDockDropWhere::IntoTabs, 0.0f, false);
    // The mix editor: a tab next to the Media tab, also fixed.
    if (editor.Layout().FindPanel(RetroMixEditorPanel::PanelId) != nullptr)
        editor.RemovePanel(RetroMixEditorPanel::PanelId);
    auto mixPanel = std::make_unique<RetroMixEditorPanel>(editor, *m_scrape);
    m_mixPanel = mixPanel.get();
    editor.AddDynamicPanel(std::string(RetroMixEditorPanel::PanelId), std::string(RetroMixEditorPanel::PanelKind), "Mix", std::move(mixPanel), "layers", false,
                           std::string(RetroMediaPanel::PanelId), GDEDockDropWhere::IntoTabs, 0.0f, false);
    // The mix cells of the Media tab edit mixes in the Mix tab.
    m_mediaPanel->SetMixEditor(m_mixPanel);
    editor.AddMenu(std::string(MenuName), "&Collection", this, "Help");
    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        tree->AddContextCommand(std::string(AddSystemsCommandId), std::string(SystemsClassName));

        // Two cells at the right end of the rows; the data classes answer for them by id (RetroTreeColumns).
        GDETreeColumn included;
        included.id = std::string(RetroTreeColumns::Included);
        included.width = 24.0f;
        included.alignment = GDEAlignment::HCenter;
        included.toolTip = "Not included";
        tree->AddColumn(included);
        GDETreeColumn games;
        games.id = std::string(RetroTreeColumns::Games);
        games.width = 56.0f;
        games.alignment = GDEAlignment::Right;
        games.toolTip = "Included games";
        tree->AddColumn(games);

        const JsonValue* stored = editor.Settings().FindSection(SettingsSection);
        const JsonValue* hidden = stored != nullptr ? stored->Find("hideExcluded") : nullptr;
        tree->SetHideInactive(hidden != nullptr && hidden->IsBool() && hidden->AsBool());
    }
}

RetroEditorExtensions::~RetroEditorExtensions() = default;

void RetroEditorExtensions::SetFileOpenerFactory(FileOpenerFactory factory)
{
    s_openerFactory = factory;
}

std::unique_ptr<GDFileOpener> RetroEditorExtensions::MakePlatformFileOpener()
{
    return std::make_unique<GDWindowsFileOpener>();
}

RetroEditorExtensions& RetroEditorExtensions::Install(GDEEditorApplication& editor)
{
    if (s_instance != nullptr && &s_instance->m_editor == &editor)
        return *s_instance;
    s_instance.reset();
    s_instance.reset(new RetroEditorExtensions(editor));
    return *s_instance;
}

void RetroEditorExtensions::Uninstall()
{
    if (s_instance != nullptr && s_instance->m_badges != nullptr)
        s_instance->m_badges->LeaveTree();
    if (s_instance != nullptr && s_instance->m_userEdits != nullptr && s_instance->m_editor.Stack().EditCompanions() == s_instance->m_userEdits.get())
        s_instance->m_editor.Stack().SetEditCompanions(nullptr);
    s_instance.reset();
}

bool RetroEditorExtensions::CanAddSystems() const
{
    GDDocument* document = m_editor.Documents().Current();
    return document != nullptr && m_dialog == nullptr && RetroSystemTableService::HasTable() && RetroSystemAdder::FindContainer(*document) != nullptr;
}

void RetroEditorExtensions::AddSystems()
{
    if (!CanAddSystems())
        return;
    GDItem* container = RetroSystemAdder::FindContainer(*m_editor.Documents().Current());
    m_dialog = m_editor.Application().AddWindow(
        std::make_unique<RetroAddSystemsDialog>(m_editor.MainWindow(), RetroSystemAdder::MissingSystems(RetroSystemTableService::Table(), *container)));
    m_closed = m_dialog->Closed.Connect(this, &RetroEditorExtensions::OnDialogClosed);
    m_dialog->Open();
}

void RetroEditorExtensions::OnDialogClosed(GDEDialogResult result)
{
    RetroAddSystemsDialog* dialog = m_dialog;
    m_dialog = nullptr;
    if (result != GDEDialogResult::Ok || dialog == nullptr)
        return;
    GDDocument* document = m_editor.Documents().Current();
    GDItem* container = document != nullptr ? RetroSystemAdder::FindContainer(*document) : nullptr;
    if (container == nullptr)
    {
        Log::Error() << "Add Systems: the project was closed while the dialog was open, so nothing was added";
        return;
    }
    const std::expected<std::size_t, Error> added =
        RetroSystemAdder::Add(m_editor.Stack(), *container, RetroSystemTableService::Table(), dialog->SelectedIds());
    if (!added)
    {
        Log::Error() << added.error();
        return;
    }
    const std::string text = std::format("Added {} {}", *added, *added == 1 ? "system" : "systems");
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
}

bool RetroEditorExtensions::HidesExcluded() const
{
    const GDEProjectTree* tree = m_editor.ProjectTree();
    return tree != nullptr && tree->HidesInactive();
}

void RetroEditorExtensions::ToggleHideExcluded()
{
    SetHideExcluded(!HidesExcluded());
}

void RetroEditorExtensions::SetHideExcluded(bool hide)
{
    GDEProjectTree* tree = m_editor.ProjectTree();
    if (tree == nullptr)
        return;
    tree->SetHideInactive(hide);
    // The section may hold other keys (now or later): change only this one.
    std::vector<JsonValue::Member> members;
    if (const JsonValue* stored = m_editor.Settings().FindSection(SettingsSection); stored != nullptr && stored->IsObject())
    {
        for (const JsonValue::Member& member : stored->Members())
        {
            if (member.first != "hideExcluded")
                members.push_back(member);
        }
    }
    members.emplace_back("hideExcluded", JsonValue::Bool(hide));
    m_editor.Settings().SetSection(std::string(SettingsSection), JsonValue::Object(std::move(members)));
    const std::expected<void, Error> saved = m_editor.Settings().Save();
    if (!saved)
        Log::Error() << saved.error();
}

void RetroEditorExtensions::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    model.AddCommand(std::string(AddSystemsCommandId));
    model.AddCommand(std::string(HideExcludedCommandId));
    m_services->BuildMenu(model);
    m_bulk->BuildMenu(model);
    m_export->BuildMenu(model);
    m_scrape->BuildMenu(model);
    m_mix->BuildMenu(model);
    m_browser->BuildMenu(model);
}

void RetroEditorExtensions::ExecuteCustomItem(std::string_view menuName, int tag)
{
    (void)menuName;
    (void)tag;
}

} // namespace RetroManager
