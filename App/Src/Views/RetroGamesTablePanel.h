#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Menus/GDEMenuProvider.h"
#include "Signals.h"
#include "Views/RetroGamesTableModel.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDCommandStack;
class GDDocument;
class GDEDocumentManager;
class GDELabel;
class GDESearchField;
class GDETableView;
class GDSelection;
} // namespace GenericData

namespace RetroManager
{

// The "Games" panel: the games of the selected system as a table with the columns Name, Included, Ranking, Rating, Dump, Region, Source and ROM
// (RetroGamesTableModel). It sits next to the library's Table panel, which shows every property of a game (about seventy columns).
//
// - The system is the selected system, or the system of the selected game; a selection of anything else leaves the table as it is.
// - A click on a column header sorts by it (again: descending). The sort is view state: the project and its undo stack are not touched.
// - Selecting rows selects the games in the editor's selection (the property panel follows) and the other way round.
// - Included is changed with Space, Return, a double click on the cell or the context menu (Include / Exclude Selected): on every
//   selected row when the row is selected, else on that row alone, always to the opposite of the row's present value, in ONE undo step.
//   The tree's X marks and the included counts follow, since it is the very property command of the property panel.
// - The search field shows only the games whose name contains the text.
class RetroGamesTablePanel : public GenericData::GDEWidget, public GenericData::GDEMenuProvider
{
public:
    // The tags of the context menu.
    static constexpr int TagInclude = 1;
    static constexpr int TagExclude = 2;
    static constexpr std::string_view PanelId = "RetroGames";
    static constexpr std::string_view PanelKind = "RetroGamesTable";

    RetroGamesTablePanel(GenericData::GDEDocumentManager& documents, GenericData::GDSelection& selection, GenericData::GDCommandStack& stack);
    ~RetroGamesTablePanel() override;
    RetroGamesTablePanel(const RetroGamesTablePanel&) = delete;
    RetroGamesTablePanel& operator=(const RetroGamesTablePanel&) = delete;

    GenericData::GDETableView* Table() const { return m_table; }
    RetroGamesTableModel& Model() { return m_model; }
    const RetroGamesTableModel& Model() const { return m_model; }
    GenericData::GDELabel* Label() const { return m_label; }
    GenericData::GDESearchField* SearchField() const { return m_search; }
    // The system whose games the table shows, or null.
    RetroSystem* System() const { return m_model.System(); }

    // Shows only the games whose name contains `text`.
    void SetSearchText(const std::string& text);
    // The games of the selected rows, in row order.
    std::vector<RetroGame*> SelectedGames() const;
    // Includes or excludes the selected games in one undo step; the number of games changed.
    std::size_t SetSelectedIncluded(bool included);
    // Sets IsIncluded of the games to the opposite of the first one's value (one undo step); the number changed.
    std::size_t ToggleIncluded(const std::vector<RetroGame*>& games);

    bool OnKeyDown(const GenericData::GDEKeyEvent& event) override;

    void BuildMenu(std::string_view menuName, GenericData::GDEMenuModel& model) override;
    void ExecuteCustomItem(std::string_view menuName, int tag) override;

private:
    void OnDocumentOpened(GenericData::GDDocument& document);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnSelectionChanged();
    void OnTableSelectionChanged();
    void OnModelReset();
    void OnCellActivated(int row, int column);
    void OnContextMenuRequested(int row, int column, GenericData::GDEPoint globalPosition);
    void OnSearchChanged(const std::string& text);
    void RefreshLabel();
    void SyncRowSelection();
    // The system that the editor's selection asks for; the present one when the selection says nothing.
    RetroSystem* SystemForSelection() const;
    std::size_t SetIncluded(const std::vector<RetroGame*>& games, bool included);

    GenericData::GDEDocumentManager& m_documents;
    GenericData::GDSelection& m_selection;
    GenericData::GDCommandStack& m_stack;
    RetroGamesTableModel m_model;
    GenericData::GDELabel* m_label = nullptr;
    GenericData::GDESearchField* m_search = nullptr;
    GenericData::GDETableView* m_table = nullptr;
    bool m_pushing = false;
    bool m_syncing = false;
};

} // namespace RetroManager
