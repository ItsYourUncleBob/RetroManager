#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Application/GDEThumbnailCache.h"
#include "Dialogs/GDEDialog.h"
#include "GDDocument.h"
#include "Scraper/Pixelcade/PixelcadeReviewList.h"
#include "Signals.h"
#include "Views/RetroPixelcadeReviewModel.h"

namespace GenericData
{
class GDEButton;
class GDEEditorApplication;
class GDEGridView;
class GDELabel;
class GDEMessageDialog;
} // namespace GenericData

namespace RetroManager
{

class RetroScrapeCommands;

// Review Pixelcade Matches: the matches of the Pixelcade marquee folder that are not certain (score 0.5 up to 0.85), page by page like Bulk Classify
// (24 a page, a grid of cells; see RetroPixelcadeReviewModel). Select a cell, then:
//   Accept             the game's slot takes the marquee file (used where it is, locked), as ONE undo step ("Accept Pixelcade Marquee"); the row leaves
//   Skip               the row leaves the list for now (nothing is changed; the next review finds it again)
//   Accept All Shown   every row of the page, as ONE undo step ("Accept N Pixelcade Marquees"); a row that is refused stays and the reason is shown
// Double click or Return accepts the cell. "12 questionable matches; 3 accepted" says where the review is. With nothing to show the
// dialog says why: no Pixelcade folder (and where to set it), no slot that asks Pixelcade, or nothing questionable.
//
// The list is a copy made when the dialog opened (PixelcadeReviewList::Build): it does not follow later changes of the project, but an accept checks the
// project again and says why it cannot. The dialog is modal over the main window, so no job runs while it is open; it closes with the project.
class RetroPixelcadeReviewDialog : public GenericData::GDEDialog
{
public:
    static constexpr int PageSize = 24;
    static constexpr int CellWidth = 200;

    RetroPixelcadeReviewDialog(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape, PixelcadeReviewReport report);
    ~RetroPixelcadeReviewDialog() override;

    // --- what it shows ---
    RetroPixelcadeReviewModel& Model() { return m_model; }
    GenericData::GDEGridView* Grid() const { return m_grid; }
    GenericData::GDELabel* CountLabel() const { return m_count; }
    GenericData::GDELabel* PageLabel() const { return m_pageLabel; }
    GenericData::GDELabel* StateLabel() const { return m_state; }
    GenericData::GDEButton* AcceptButton() const { return m_accept; }
    GenericData::GDEButton* SkipButton() const { return m_skip; }
    GenericData::GDEButton* AcceptAllButton() const { return m_acceptAll; }
    GenericData::GDEButton* PrevButton() const { return m_prev; }
    GenericData::GDEButton* NextButton() const { return m_next; }
    GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }
    GenericData::GDEThumbnailCache& Thumbnails() { return m_thumbnails; }
    // The rows still to decide, in order.
    [[nodiscard]] const std::vector<PixelcadeReviewEntry>& Entries() const { return m_entries; }
    [[nodiscard]] int Total() const { return m_total; }
    [[nodiscard]] int AcceptedCount() const { return m_accepted; }
    [[nodiscard]] int SkippedCount() const { return m_skipped; }
    [[nodiscard]] int PageIndex() const { return m_page; }
    [[nodiscard]] int PageCount() const;
    // The text under the title when there is nothing to show; empty when there are rows.
    [[nodiscard]] const std::string& StateText() const { return m_stateText; }
    [[nodiscard]] const std::string& LastError() const { return m_lastError; }

    // The text of the empty states (a pure function of the report; also used by tests).
    [[nodiscard]] static std::string EmptyText(const PixelcadeReviewReport& report);

    // --- actions ---
    [[nodiscard]] bool CanChange() const;
    // The cell (an item of the page) is accepted / skipped; false when it may not or cannot (the reason is shown for a refusal).
    bool Accept(int item);
    bool Skip(int item);
    // Every row of the page; returns how many were accepted.
    int AcceptAllShown();
    void GoToPage(int page);
    void PrevPage() { GoToPage(m_page - 1); }
    void NextPage() { GoToPage(m_page + 1); }

    void RequestCancel() override { GenericData::GDEDialog::Close(GenericData::GDEDialogResult::Close); }

private:
    void BuildPage();
    void UpdateState();
    void OnAcceptClicked();
    void OnSkipClicked();
    void OnAcceptAllClicked() { (void)AcceptAllShown(); }
    void OnPrevClicked() { PrevPage(); }
    void OnNextClicked() { NextPage(); }
    void OnCloseClicked() { GenericData::GDEDialog::Close(GenericData::GDEDialogResult::Close); }
    void OnItemActivated(int item) { (void)Accept(item); }
    void OnSelectionChanged() { UpdateState(); }
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void ShowError(const std::string& text);
    [[nodiscard]] int SelectedItem() const;
    [[nodiscard]] std::size_t PageFirst() const { return static_cast<std::size_t>(m_page) * PageSize; }
    [[nodiscard]] std::size_t PageEnd() const;

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    GenericData::GDDocument* m_document = nullptr;
    PixelcadeReviewReport m_report;
    GenericData::GDEThumbnailCache m_thumbnails;
    RetroPixelcadeReviewModel m_model;
    GenericData::GDELabel* m_count = nullptr;
    GenericData::GDELabel* m_state = nullptr;
    GenericData::GDELabel* m_pageLabel = nullptr;
    GenericData::GDEGridView* m_grid = nullptr;
    GenericData::GDEButton* m_accept = nullptr;
    GenericData::GDEButton* m_skip = nullptr;
    GenericData::GDEButton* m_acceptAll = nullptr;
    GenericData::GDEButton* m_prev = nullptr;
    GenericData::GDEButton* m_next = nullptr;
    GenericData::GDEButton* m_close = nullptr;
    std::vector<PixelcadeReviewEntry> m_entries;
    std::string m_stateText;
    int m_total = 0;
    int m_accepted = 0;
    int m_skipped = 0;
    int m_page = 0;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
    std::string m_lastError;
};

} // namespace RetroManager
