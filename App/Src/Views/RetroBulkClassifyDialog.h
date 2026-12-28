#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Application/GDEThumbnailCache.h"
#include "Dialogs/GDEDialog.h"
#include "Dialogs/GDEFileDialog.h"
#include "Menus/GDEMenuProvider.h"
#include "Scraper/Media/BulkClassifyList.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Signals.h"
#include "UniqueId.h"
#include "Views/RetroBulkClassifyModel.h"

namespace GenericData
{
class GDDocument;
class GDEButton;
class GDEDropdown;
class GDEEditorApplication;
class GDELabel;
class GDEMessageDialog;
} // namespace GenericData

namespace RetroManager
{

class RetroAlternativesDialog;
class RetroBulkClassifyGridView;
class RetroGame;
class RetroScrapeCommands;

// Bulk Classify: ONE slot of many games, page by page. A chooser of the slot (the configured slots that apply to the games, never a mix source), a
// chooser of the filter (All, Missing, Has Alternatives, Not Locked) and a grid of 24 cells, one game each: the game's image for the slot with the
// game's name as its label ("Game > Clear Logo" when a fallback filled the slot), drawn like the Media panel's cells. Prev and Next, Page Up and
// Page Down move between pages; "Page 2 of 7, 150 games" says where. A page is 24 games (as in the old tool) whatever the size of the dialog: the
// grid scrolls inside the page.
//
// The games come from the command (the effectively included games of the selected systems, or the selected games, in the project's order) and are
// kept as ids. Only the visible page is resolved in full and only its painted cells ask for thumbnails (decoded on the workers by the dialog's
// GDEThumbnailCache), the size and the alternatives mark.
//
// The actions of a cell are the Media panel's: a double click or Return and the context menu's "View Alternatives..." open the Alternatives dialog of
// that game's slot (modal over this dialog); "Use Local Image..." and "Use Local Image and Make Preferred..." ask for a file; a file dropped on a cell
// is that game's local image; "Lock" and "Unlock". Each one changes ONE game and is one undo step. After a change (also an undo from outside) the list
// is made again and the page stays where it is (it moves back when the list got shorter); the selected cell stays selected while its game is on the page.
//
// The dialog is modal over the main window (a dialog the library keeps modal can open a modal dialog of its own, so the Alternatives dialog opens over
// this one), so no job can start while it is open; its actions are disabled while the scrape commands are busy all the same, as the Media panel's
// are. It closes when the project closes.
class RetroBulkClassifyDialog : public GenericData::GDEDialog, public GenericData::GDEMenuProvider
{
public:
    static constexpr int PageSize = 24;
    static constexpr int CellWidth = 150;
    static constexpr int TagViewAlternatives = 1;
    static constexpr int TagUseLocal = 2;
    static constexpr int TagUseLocalPreferred = 3;
    static constexpr int TagLock = 4;
    static constexpr int TagUnlock = 5;

    // `gameIds` in the project's order (BulkClassifyList::GamesFor); `title` names what they are ("snes", "3 games").
    RetroBulkClassifyDialog(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape, std::vector<GenericData::UniqueId> gameIds, std::string title);
    ~RetroBulkClassifyDialog() override;

    // --- what it shows ---
    RetroBulkClassifyModel& Model() { return m_model; }
    const RetroBulkClassifyModel& Model() const { return m_model; }
    RetroBulkClassifyGridView* Grid() const { return m_grid; }
    GenericData::GDEDropdown* SlotChooser() const { return m_slotChooser; }
    GenericData::GDEDropdown* FilterChooser() const { return m_filterChooser; }
    GenericData::GDELabel* PageLabel() const { return m_pageLabel; }
    GenericData::GDEButton* PrevButton() const { return m_prev; }
    GenericData::GDEButton* NextButton() const { return m_next; }
    GenericData::GDEButton* CloseButton() const { return m_close; }
    MediaAvailability& Availability() { return m_availability; }
    GenericData::GDEThumbnailCache& Thumbnails() { return m_thumbnails; }
    [[nodiscard]] const std::vector<BulkClassifySlot>& Slots() const { return m_slots; }
    // The games that pass the slot and the filter, all pages.
    [[nodiscard]] const std::vector<GenericData::UniqueId>& Entries() const { return m_entries; }
    [[nodiscard]] int PageIndex() const { return m_page; }
    [[nodiscard]] int PageCount() const;
    // The slot and the filter now chosen.
    [[nodiscard]] GenericData::UniqueId CurrentSlotId() const;
    [[nodiscard]] BulkClassifyFilter CurrentFilter() const { return m_filter; }

    // --- navigation ---
    void SetSlot(int index);
    void SetFilter(BulkClassifyFilter filter);
    // Goes to a page (clamped); the cells are made again.
    void GoToPage(int page);
    void PrevPage() { GoToPage(m_page - 1); }
    void NextPage() { GoToPage(m_page + 1); }
    // Makes the list and the page again from the project as it is now; the page stays (clamped).
    void Refresh();
    // The cache changed (a fetch added pictures): the marks are asked again.
    void InvalidateCache();

    // --- actions on a cell (an item of the page) ---
    bool ViewAlternatives(int item);
    void UseLocalImage(int item, bool makePreferred);
    bool UseLocalImageFile(int item, const std::filesystem::path& file, bool makePreferred);
    bool SetLocked(int item, bool locked);
    [[nodiscard]] bool CanViewAlternatives(int item) const;
    [[nodiscard]] bool CanUseLocalImage(int item) const;
    [[nodiscard]] bool CanLock(int item) const;
    [[nodiscard]] bool CanUnlock(int item) const;

    [[nodiscard]] RetroAlternativesDialog* AlternativesDialog() const { return m_alternatives; }
    [[nodiscard]] GenericData::GDEFileDialog* FileDialog() const { return m_fileDialog.get(); }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    [[nodiscard]] const std::string& LastError() const { return m_lastError; }

    // The title bar's close and Escape: the Close button.
    void RequestCancel() override { GenericData::GDEDialog::Close(GenericData::GDEDialogResult::Close); }

    void BuildMenuFor(int item, GenericData::GDEMenuModel& model);
    void BuildMenu(std::string_view menuName, GenericData::GDEMenuModel& model) override;
    void ExecuteCustomItem(std::string_view menuName, int tag) override;

private:
    void RebuildList();
    void BuildPage();
    void UpdatePager();
    void OnSlotChosen(int index);
    void OnFilterChosen(int index);
    void OnPageRequested(int delta) { GoToPage(m_page + delta); }
    void OnPrevClicked() { PrevPage(); }
    void OnNextClicked() { NextPage(); }
    void OnCloseClicked() { GenericData::GDEDialog::Close(GenericData::GDEDialogResult::Close); }
    void OnItemActivated(int item) { (void)ViewAlternatives(item); }
    void OnContextMenuRequested(int item, GenericData::GDEPoint globalPosition);
    void OnFilesDropped(int item, const std::vector<std::string>& paths);
    void OnStackChanged();
    void OnCacheChanged();
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnAlternativesClosed(GenericData::GDEDialogResult result);
    void OnFileChosen(const std::vector<std::filesystem::path>& files);
    void OnFileCancelled() {}
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void ShowError(const std::string& command, const std::string& text);
    [[nodiscard]] bool CanChange() const;
    [[nodiscard]] bool IsImageFile(const std::string& path) const;
    [[nodiscard]] std::vector<const RetroGame*> Games() const;

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    GenericData::GDDocument* m_document = nullptr;
    std::vector<GenericData::UniqueId> m_gameIds;
    GenericData::GDEThumbnailCache m_thumbnails;
    MediaAvailability m_availability;
    RetroBulkClassifyModel m_model;
    GenericData::GDEDropdown* m_slotChooser = nullptr;
    GenericData::GDEDropdown* m_filterChooser = nullptr;
    RetroBulkClassifyGridView* m_grid = nullptr;
    GenericData::GDELabel* m_pageLabel = nullptr;
    GenericData::GDEButton* m_prev = nullptr;
    GenericData::GDEButton* m_next = nullptr;
    GenericData::GDEButton* m_close = nullptr;
    std::vector<BulkClassifySlot> m_slots;
    GenericData::UniqueId m_slotId;
    BulkClassifyFilter m_filter = BulkClassifyFilter::All;
    std::vector<GenericData::UniqueId> m_entries;
    int m_page = 0;
    bool m_building = false;
    GenericData::UniqueId m_keptGameId;
    // The cell of the open context menu / file dialog (the game's id: the page can change before the answer).
    int m_menuItem = -1;
    GenericData::UniqueId m_askGameId;
    bool m_askPreferred = false;
    RetroAlternativesDialog* m_alternatives = nullptr;
    GenericData::Connection m_alternativesClosed;
    std::unique_ptr<GenericData::GDEFileDialog> m_fileDialog;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
    std::string m_lastError;
};

} // namespace RetroManager
