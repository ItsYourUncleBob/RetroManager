#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "Application/GDEThumbnailCache.h"
#include "Dialogs/GDEDialog.h"
#include "Menus/GDEMenuProvider.h"
#include "Scraper/Media/MediaSelection.h"
#include "Views/RetroAlternativesModel.h"
#include "Views/RetroAlternativesRun.h"
#include "Views/RetroAlternativesTarget.h"

namespace GenericData
{
class GDEButton;
class GDEEditorApplication;
class GDEMessageDialog;
class GDEWindow;
class GDELabel;
class GDDocument;
} // namespace GenericData

namespace RetroManager
{

class RetroAlternativesGridView;
class RetroScrapeCommands;

// The other pictures of one slot (of a game, of a system, or of a node no slot owns), to choose from. It shows at once what the cache has
// (AlternativesCollector); when nothing else works on the scrape cache it also starts a fetch of alternatives in the background (a ScrapeRunTask of
// the alternatives kind on the application's workers: ScreenScraper and LaunchBox are asked on the worker, never on the main thread) and adds the new
// pictures to the grid as they arrive. The status line says "Searching... (n found)", then how many there are and why a source was not used. When
// a job (or a command) is running the dialog shows the cached pictures only and says so.
//
// The fetch reserves the scrape cache while it runs (RetroScrapeCommands::BeginExternalRun), so no scrape command can start on top of it, and the
// reservation is given back when the task has been delivered. The progress dialog is not used: this dialog shows the progress itself.
//
// Select (double click, Return), Select and Make Preferred (Shift + double click, Shift + Return, the button) and the context menu apply the picture
// through MediaSelection: one undo step in the project, the pin saved in MediaCache.dat (not an undo step), and the dialog closes. A choice made while the
// search is running stops the search first (the cache is locked until it has stopped) and is applied when it has: the dialog says so. Closing (the
// button, Escape, the title bar) stops a running search the same way and closes when it has stopped; the project is not changed. A failure is
// logged, shown in a message dialog and in the status line, and the dialog stays open.
//
// HasAlternatives of the node is NOT written: see Docs/Design/ScraperViews.md ("User interface").
//
// Asynchronous like every dialog of the library: add it with GDEApplication::AddWindow, connect to Closed and Open.
class RetroAlternativesDialog : public GenericData::GDEDialog, public GenericData::GDEMenuProvider
{
public:
    static constexpr int TagSelect = 1;
    static constexpr int TagSelectPreferred = 2;

    // `parent` is the window the dialog is modal over: the main window when null, the Bulk Classify dialog when that one opens it.
    RetroAlternativesDialog(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape, RetroAlternativesTarget target,
                            GenericData::GDEWindow* parent = nullptr);
    ~RetroAlternativesDialog() override;

    // Shows the dialog and starts the search when nothing else works on the cache.
    void Open() override;
    // The title bar's close and Escape: the same as the Close button.
    void Close() override;
    void RequestCancel() override;
    using GenericData::GDEDialog::Close;
    // Stops a running search and closes (at once when none runs).
    void RequestClose();

    // --- what it shows ---
    RetroAlternativesModel& Model() { return m_model; }
    const RetroAlternativesModel& Model() const { return m_model; }
    RetroAlternativesGridView* Grid() const { return m_grid; }
    GenericData::GDELabel* StatusLabel() const { return m_status; }
    GenericData::GDEButton* SelectButton() const { return m_select; }
    GenericData::GDEButton* PreferredButton() const { return m_preferred; }
    GenericData::GDEButton* CloseButton() const { return m_close; }
    RetroAlternativesRun& Run() { return *m_run; }
    // The search was started (and has not been given up), is running, or was not started because a job runs (the cached pictures only).
    [[nodiscard]] bool WasSearchStarted() const { return m_searchStarted; }
    [[nodiscard]] bool IsSearching() const { return m_run->IsRunning(); }
    [[nodiscard]] bool IsCachedOnly() const { return m_cachedOnly; }
    // The pictures a fetch brought (not those that were in the cache at the start).
    [[nodiscard]] std::size_t ArrivedCount() const { return m_arrived; }

    // --- actions ---
    // Chooses the picture of an item. True when it was applied, or will be when the search has stopped; false when there is no such item or it failed.
    bool SelectItem(int item, bool makePreferred);
    // What the dialog selected, once it has.
    [[nodiscard]] const std::optional<SelectionResult>& Selected() const { return m_selected; }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    [[nodiscard]] const std::string& LastError() const { return m_lastError; }

    // The context menu of an item, and the choice of one of its entries (what the menu does).
    void BuildMenuFor(int item, GenericData::GDEMenuModel& model);
    void ExecuteMenuFor(int item, int tag);
    void BuildMenu(std::string_view menuName, GenericData::GDEMenuModel& model) override;
    void ExecuteCustomItem(std::string_view menuName, int tag) override;

private:
    struct Pending
    {
        MediaRecord record;
        bool makePreferred = false;
    };

    void LoadCached();
    void StartSearch();
    void OnArrived(const MediaRecord& record);
    void OnRunFinished();
    void OnItemActivated(int item);
    void OnSelectionChanged();
    void OnContextMenuRequested(int item, GenericData::GDEPoint globalPosition);
    void OnSelectClicked() { (void)SelectItem(CurrentSelectedItem(), false); }
    void OnPreferredClicked() { (void)SelectItem(CurrentSelectedItem(), true); }
    void OnCloseClicked() { RequestClose(); }
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    [[nodiscard]] int CurrentSelectedItem() const;
    [[nodiscard]] bool Apply(const MediaRecord& record, bool makePreferred);
    void Fail(const std::string& text);
    void UpdateStatus();
    void UpdateButtons();

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    RetroAlternativesTarget m_target;
    GenericData::GDDocument* m_document = nullptr;
    GenericData::GDEThumbnailCache m_thumbnails;
    RetroAlternativesModel m_model;
    std::unique_ptr<RetroAlternativesRun> m_run;
    RetroAlternativesGridView* m_grid = nullptr;
    GenericData::GDELabel* m_status = nullptr;
    GenericData::GDEButton* m_select = nullptr;
    GenericData::GDEButton* m_preferred = nullptr;
    GenericData::GDEButton* m_close = nullptr;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
    std::string m_systemId;
    std::filesystem::path m_cacheRoot;
    // The slot's own primary media type (the pin of "make preferred"), -1 for an orphan.
    int m_primaryType = -1;
    bool m_isSystemSlot = false;
    bool m_searchStarted = false;
    bool m_cachedOnly = false;
    bool m_closeWhenStopped = false;
    bool m_holdsReservation = false;
    std::optional<Pending> m_pending;
    std::optional<SelectionResult> m_selected;
    std::size_t m_arrived = 0;
    std::string m_note;
    std::string m_lastError;
    int m_menuItem = -1;
};

} // namespace RetroManager
