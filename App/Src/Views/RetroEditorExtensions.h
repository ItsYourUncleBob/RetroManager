#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Dialogs/GDEDialog.h"
#include "Menus/GDEMenuProvider.h"
#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
} // namespace GenericData

namespace RetroManager
{

class RetroAddSystemsDialog;
class RetroImageBrowserHost;
class RetroLegacyImportCommands;
class RetroBulkCommands;
class RetroGamesTablePanel;
class RetroHelpCommands;
class RetroMediaPanel;
class RetroMissingMediaDecorator;
class RetroMixCommands;
class RetroMixEditorPanel;
class RetroExportCommands;
class RetroScrapeCommands;
class RetroServiceCommands;
class RetroSourceGameListCommands;
class RetroUserEditCompanions;

// What RetroManager adds to the library's editor once it exists: the command "Retro.AddSystems" ("Add Systems..."), the checkable command
// "Retro.HideExcluded", the two tree columns ("included" and "games", see RetroTreeColumns), the application
// menu "Collection" that holds the commands (later stages add Import, Filter and Export there) and the entry of the same command in the project
// tree's context menu of a RetroSystems item. The command lists the systems of the system table that the project does not have yet in
// RetroAddSystemsDialog and, on OK, creates a RetroSystem for each ticked one in ONE undo step (RetroSystemAdder).
//
// The import and hash commands (RetroServiceCommands) and "Browse Image..." with the image browser panels (RetroImageBrowserHost) are
// installed here too, and their entries are part of the "Collection" menu.
//
// Install must run right after GDEEditorApplication::Create: the program does it from RetroStartup::OnEditorCreated, which is the
// launcher's onEditorCreated callback; the UI tests call it directly.
class RetroEditorExtensions : public GenericData::SignalReceiver, public GenericData::GDEMenuProvider
{
public:
    static constexpr std::string_view AddSystemsCommandId = "Retro.AddSystems";
    static constexpr std::string_view HideExcludedCommandId = "Retro.HideExcluded";
    // The section of the user settings that holds the toggle.
    static constexpr std::string_view SettingsSection = "RetroManager";
    static constexpr std::string_view MenuName = "Collection";
    // The class whose project-tree context menu offers the command.
    static constexpr std::string_view SystemsClassName = "RetroSystems";

    // Registers the commands, the menu, the context-menu entry and the project tree's columns for `editor`, which must outlive the extensions.
    // The extensions are kept until Uninstall (call it before the editor is destroyed). Installing again for the same editor changes nothing
    // and returns the extensions that are there; for another editor they are replaced.
    static RetroEditorExtensions& Install(GenericData::GDEEditorApplication& editor);
    // Releases the extensions (tests, before the editor goes away).
    static void Uninstall();

    ~RetroEditorExtensions() override;
    RetroEditorExtensions(const RetroEditorExtensions&) = delete;
    RetroEditorExtensions& operator=(const RetroEditorExtensions&) = delete;

    // The commands that run the import and hash services as jobs, and the image browser's host.
    RetroServiceCommands& Services() { return *m_services; }
    // The bulk curation commands (Include All, Order Alphabetically ...).
    RetroBulkCommands& Bulk() { return *m_bulk; }
    // Import Legacy Project (File menu).
    RetroLegacyImportCommands& LegacyImport() { return *m_legacy; }
    // Write Gamelist To Source (Collection menu, the context menu of a folder source).
    RetroSourceGameListCommands& SourceGameLists() { return *m_sourceLists; }
    // RetroManager Help and the About information (Help menu).
    RetroHelpCommands& Help() { return *m_help; }
    RetroExportCommands& Export() { return *m_export; }
    // The scraping commands (Scrape Project, Fill ScreenScraper Cache, the account dialog ...).
    RetroScrapeCommands& Scrape() { return *m_scrape; }
    // The "Games" panel: the games of the selected system as a table.
    RetroGamesTablePanel& GamesPanel() { return *m_gamesPanel; }
    // The "Media" panel: the images of the selected game or system as cells.
    RetroMediaPanel& MediaPanel() { return *m_mediaPanel; }
    // The "Mix" panel: the mix of the selected tree item on a canvas.
    RetroMixEditorPanel& MixPanel() { return *m_mixPanel; }
    // The mix commands (Add Marquee Mix).
    RetroMixCommands& Mix() { return *m_mix; }
    RetroImageBrowserHost& Browser() { return *m_browser; }
    // The project tree's badges for missing media.
    RetroMissingMediaDecorator& Badges() { return *m_badges; }

    // Opens the Add Systems dialog (what the command does); nothing while it is open, no project is open or the table is empty.
    void AddSystems();
    // True while a project is open and the system table has systems.
    bool CanAddSystems() const;
    // The open dialog, or null.
    RetroAddSystemsDialog* Dialog() const { return m_dialog; }

    // The checkable command "Retro.HideExcluded" ("Hide Excluded"): the project tree hides the items that are not effectively included (a
    // system that is not included with its games, a game that is not included) while it is on. Remembered in the user settings.
    void ToggleHideExcluded();
    bool HidesExcluded() const;

    // The "Collection" menu: the commands.
    void BuildMenu(std::string_view menuName, GenericData::GDEMenuModel& model) override;
    void ExecuteCustomItem(std::string_view menuName, int tag) override;

private:
    explicit RetroEditorExtensions(GenericData::GDEEditorApplication& editor);
    void OnDialogClosed(GenericData::GDEDialogResult result);
    void SetHideExcluded(bool hide);

    GenericData::GDEEditorApplication& m_editor;
    RetroAddSystemsDialog* m_dialog = nullptr;
    GenericData::Connection m_closed;
    std::unique_ptr<RetroServiceCommands> m_services;
    std::unique_ptr<RetroBulkCommands> m_bulk;
    std::unique_ptr<RetroLegacyImportCommands> m_legacy;
    std::unique_ptr<RetroSourceGameListCommands> m_sourceLists;
    std::unique_ptr<RetroHelpCommands> m_help;
    std::unique_ptr<RetroExportCommands> m_export;
    std::unique_ptr<RetroScrapeCommands> m_scrape;
    std::unique_ptr<RetroMixCommands> m_mix;
    std::unique_ptr<RetroMissingMediaDecorator> m_badges;
    std::unique_ptr<RetroUserEditCompanions> m_userEdits;
    RetroGamesTablePanel* m_gamesPanel = nullptr; // owned by the dock layout
    RetroMediaPanel* m_mediaPanel = nullptr;      // owned by the dock layout
    RetroMixEditorPanel* m_mixPanel = nullptr;    // owned by the dock layout
    std::unique_ptr<RetroImageBrowserHost> m_browser;
    static inline std::unique_ptr<RetroEditorExtensions> s_instance;
};

} // namespace RetroManager
