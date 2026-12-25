#include "Views/RetroGamesTablePanel.h"

#include <algorithm>
#include <format>

#include "Application/GDEWindow.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Layout/GDEBoxLayout.h"
#include "Menus/GDEMenuModel.h"
#include "Menus/GDEPopupMenu.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDESearchField.h"
#include "Widgets/GDETableView.h"
#include "Widgets/GDEWidgetSupport.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// Keeps a flag raised for the lifetime of the object.
class FlagScope
{
public:
    explicit FlagScope(bool& flag) : m_flag(flag), m_before(flag) { m_flag = true; }
    ~FlagScope() { m_flag = m_before; }
    FlagScope(const FlagScope&) = delete;
    FlagScope& operator=(const FlagScope&) = delete;

private:
    bool& m_flag;
    bool m_before;
};

} // namespace

RetroGamesTablePanel::RetroGamesTablePanel(GDEDocumentManager& documents, GDSelection& selection, GDCommandStack& stack)
    : GDEWidget("retroGamesPanel"), m_documents(documents), m_selection(selection), m_stack(stack)
{
    auto columnLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = columnLayout.get();
    column->SetMargins(GDEInsets{GDEWidgetSupport::Metric("viewInset"), 0.0f, GDEWidgetSupport::Metric("viewInset"), GDEWidgetSupport::Metric("viewInset")});
    column->SetSpacing(0.0f);
    SetLayout(std::move(columnLayout));

    auto* toolbar = AddChild(std::make_unique<GDEWidget>("retroGamesToolbar"));
    auto rowLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* row = rowLayout.get();
    toolbar->SetLayout(std::move(rowLayout));
    m_label = toolbar->AddChild(std::make_unique<GDELabel>());
    m_label->SetToolTip("The system whose games the table shows");
    m_search = toolbar->AddChild(std::make_unique<GDESearchField>());
    m_search->SetToolTip("Show only the games whose name contains this text");
    row->AddWidget(m_label, 2.0f);
    row->AddWidget(m_search, 1.0f);
    column->AddWidget(toolbar, 0.0f);

    m_table = AddChild(std::make_unique<GDETableView>());
    m_table->SetSelectionMode(GDESelectionMode::Extended);
    m_table->SetModel(&m_model);
    column->AddWidget(m_table, 1.0f);

    m_search->SearchChanged.Connect(this, &RetroGamesTablePanel::OnSearchChanged);
    m_table->SelectionChanged.Connect(this, &RetroGamesTablePanel::OnTableSelectionChanged);
    m_table->CellActivated.Connect(this, &RetroGamesTablePanel::OnCellActivated);
    m_table->ContextMenuRequested.Connect(this, &RetroGamesTablePanel::OnContextMenuRequested);
    // The view connected to the model first, so it has cleared its selection before the panel hears about a reset.
    m_model.Reset.Connect(this, &RetroGamesTablePanel::OnModelReset);
    m_model.LabelChanged.Connect(this, &RetroGamesTablePanel::RefreshLabel);
    m_selection.Changed.Connect(this, &RetroGamesTablePanel::OnSelectionChanged);
    m_documents.DocumentOpened.Connect(this, &RetroGamesTablePanel::OnDocumentOpened);
    m_documents.DocumentClosing.Connect(this, &RetroGamesTablePanel::OnDocumentClosing);

    RefreshLabel();
    if (m_documents.Current() != nullptr)
        OnDocumentOpened(*m_documents.Current());
}

RetroGamesTablePanel::~RetroGamesTablePanel()
{
    m_table->SetModel(nullptr);
}

void RetroGamesTablePanel::OnDocumentOpened(GDDocument& document)
{
    m_model.SetDocument(&document);
    OnSelectionChanged();
}

void RetroGamesTablePanel::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    m_model.SetDocument(nullptr);
    RefreshLabel();
}

RetroSystem* RetroGamesTablePanel::SystemForSelection() const
{
    for (GDObject* object : m_selection.Objects())
    {
        if (auto* system = dynamic_cast<RetroSystem*>(object))
            return system;
        if (auto* game = dynamic_cast<RetroGame*>(object))
            return dynamic_cast<RetroSystem*>(game->Owner());
    }
    return m_model.System();
}

void RetroGamesTablePanel::OnSelectionChanged()
{
    if (m_pushing)
        return; // the user selected rows of this very table: the system stays
    RetroSystem* system = SystemForSelection();
    if (system != m_model.System())
    {
        m_table->EndEdit();
        {
            const FlagScope syncing(m_syncing);
            m_model.SetSystem(system);
            m_table->SetModel(&m_model); // the sort indicator starts again with the model's sort
        }
    }
    SyncRowSelection();
}

void RetroGamesTablePanel::SyncRowSelection()
{
    std::vector<int> rows;
    for (const GDObject* object : m_selection.Objects())
    {
        const int row = m_model.RowOf(object);
        if (row >= 0)
            rows.push_back(row);
    }
    std::ranges::sort(rows);
    const FlagScope syncing(m_syncing);
    m_table->SetSelectedRows(rows);
}

void RetroGamesTablePanel::OnModelReset()
{
    SyncRowSelection();
}

void RetroGamesTablePanel::OnTableSelectionChanged()
{
    if (m_syncing || m_model.IsBusy())
        return;
    std::vector<GDObject*> objects;
    for (const int row : m_table->SelectedRows())
    {
        if (RetroGame* game = m_model.GameAt(row))
            objects.push_back(game);
    }
    const FlagScope pushing(m_pushing);
    m_selection.Set(std::move(objects));
}

std::vector<RetroGame*> RetroGamesTablePanel::SelectedGames() const
{
    std::vector<RetroGame*> games;
    for (const int row : m_table->SelectedRows())
    {
        if (RetroGame* game = m_model.GameAt(row))
            games.push_back(game);
    }
    return games;
}

void RetroGamesTablePanel::RefreshLabel()
{
    const RetroSystem* system = m_model.System();
    if (system == nullptr)
    {
        m_label->SetText("(select a system)");
        return;
    }
    const std::size_t all = m_model.GameCount();
    const std::size_t shown = static_cast<std::size_t>(m_model.RowCount());
    m_label->SetText(shown == all ? std::format("{}: {} games", system->Name(), all) : std::format("{}: {} of {} games", system->Name(), shown, all));
}

void RetroGamesTablePanel::SetSearchText(const std::string& text)
{
    m_search->SetText(text); // emits SearchChanged, which does the work
}

void RetroGamesTablePanel::OnSearchChanged(const std::string& text)
{
    m_table->EndEdit();
    m_model.SetSearchText(text);
}

// --- changing Included ---------------------------------------------------------------------------------------

std::size_t RetroGamesTablePanel::SetIncluded(const std::vector<RetroGame*>& games, bool included)
{
    std::vector<RetroGame*> changing;
    for (RetroGame* game : games)
    {
        if (game->IsIncluded() != included)
            changing.push_back(game);
    }
    if (changing.empty())
        return 0;
    const std::string text = changing.size() == 1 ? std::format("{} {}", included ? "Include" : "Exclude", changing.front()->Name())
                                                  : std::format("{} {} games", included ? "Include" : "Exclude", changing.size());
    GDTransaction transaction(m_stack, text);
    for (RetroGame* game : changing)
    {
        std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, "IsIncluded", Value::From(included));
        if (set)
            transaction.Execute(std::move(*set));
    }
    const std::size_t count = transaction.Count();
    transaction.Commit();
    return count;
}

std::size_t RetroGamesTablePanel::SetSelectedIncluded(bool included)
{
    return SetIncluded(SelectedGames(), included);
}

std::size_t RetroGamesTablePanel::ToggleIncluded(const std::vector<RetroGame*>& games)
{
    if (games.empty())
        return 0;
    return SetIncluded(games, !games.front()->IsIncluded());
}

void RetroGamesTablePanel::OnCellActivated(int row, int column)
{
    if (column != RetroGamesTableModel::IncludedColumn)
        return;
    RetroGame* game = m_model.GameAt(row);
    if (game == nullptr)
        return;
    // On a selected row the toggle is for all the selected rows, led by this row's value; else for this row alone.
    std::vector<RetroGame*> games;
    if (m_table->IsRowSelected(row))
    {
        games.push_back(game);
        for (RetroGame* other : SelectedGames())
        {
            if (other != game)
                games.push_back(other);
        }
    }
    else
        games.push_back(game);
    (void)ToggleIncluded(games);
}

bool RetroGamesTablePanel::OnKeyDown(const GDEKeyEvent& event)
{
    if (event.key == GDEKey::Space && event.modifiers == GDEModifiers::None && !m_table->IsEditing())
    {
        std::vector<RetroGame*> games = SelectedGames();
        if (games.empty())
        {
            if (RetroGame* current = m_model.GameAt(m_table->CurrentRow()))
                games.push_back(current);
        }
        if (games.empty())
            return false;
        (void)ToggleIncluded(games);
        return true;
    }
    return GDEWidget::OnKeyDown(event);
}

// --- the context menu ------------------------------------------------------------------------------------------

void RetroGamesTablePanel::OnContextMenuRequested(int row, int column, GDEPoint globalPosition)
{
    (void)row;
    (void)column;
    GDEWindow* window = Window();
    if (window == nullptr || m_model.System() == nullptr)
        return;
    GDEMenuModel model;
    BuildMenu("RetroGamesContext", model);
    const GDERect origin = window->GlobalGeometry();
    GDEPopupMenu::Open(*window, {globalPosition.x - origin.x, globalPosition.y - origin.y}, model, this, "RetroGamesContext");
}

void RetroGamesTablePanel::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    const bool any = !m_table->SelectedRows().empty();
    model.AddCustom("&Include Selected", TagInclude, false, any);
    model.AddCustom("&Exclude Selected", TagExclude, false, any);
}

void RetroGamesTablePanel::ExecuteCustomItem(std::string_view menuName, int tag)
{
    (void)menuName;
    if (tag == TagInclude)
        (void)SetSelectedIncluded(true);
    else if (tag == TagExclude)
        (void)SetSelectedIncluded(false);
}

} // namespace RetroManager
