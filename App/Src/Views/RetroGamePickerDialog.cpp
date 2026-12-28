#include "Views/RetroGamePickerDialog.h"

#include <memory>
#include <utility>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEListView.h"
#include "Widgets/GDESearchField.h"

namespace RetroManager
{

using namespace GenericData;

RetroGamePickerDialog::RetroGamePickerDialog(GDEWindow& parent, std::string title, std::vector<MixPreviewGame> games, const UniqueId& current)
    : GDEDialog(parent, std::move(title), {420.0f, 480.0f})
{
    m_model.SetGames(std::move(games));
    auto body = std::make_unique<GDEWidget>("retroGamePickerBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    m_search = body->AddChild(std::make_unique<GDESearchField>());
    column->AddWidget(m_search, 0.0f);
    m_list = body->AddChild(std::make_unique<GDEListView>());
    column->AddWidget(m_list, 1.0f);
    m_list->SetSelectionMode(GDESelectionMode::Single);
    m_list->SetModel(&m_model);
    SetContent(std::move(body));
    m_search->SearchChanged.Connect(this, &RetroGamePickerDialog::OnSearchChanged);
    m_list->SelectionChanged.Connect(this, &RetroGamePickerDialog::OnSelectionChanged);
    m_list->RowActivated.Connect(this, &RetroGamePickerDialog::OnRowActivated);
    m_ok = AddButton("OK", GDEDialogResult::Ok, true);
    AddButton("Cancel", GDEDialogResult::Cancel);
    SelectGame(current);
    OnSelectionChanged();
}

RetroGamePickerDialog::~RetroGamePickerDialog()
{
    m_list->SetModel(nullptr);
}

UniqueId RetroGamePickerDialog::SelectedGame() const
{
    const std::vector<int> rows = m_list->SelectedRows();
    const MixPreviewGame* game = rows.empty() ? nullptr : m_model.GameAt(rows.front());
    return game != nullptr ? game->gameId : UniqueId();
}

void RetroGamePickerDialog::SetSearchText(const std::string& text)
{
    m_search->SetText(text);
}

bool RetroGamePickerDialog::SelectGame(const UniqueId& id)
{
    const int row = id.IsNull() ? -1 : m_model.RowOfGame(id);
    if (row < 0)
        return false;
    m_list->SetCurrentRow(row);
    return true;
}

void RetroGamePickerDialog::OnSearchChanged(const std::string& text)
{
    const UniqueId keep = SelectedGame();
    m_model.SetFilter(text);
    if (!SelectGame(keep) && m_model.RowCount() > 0)
        m_list->SetCurrentRow(0);
    OnSelectionChanged();
}

void RetroGamePickerDialog::OnSelectionChanged()
{
    m_ok->SetEnabled(!SelectedGame().IsNull());
}

void RetroGamePickerDialog::OnRowActivated(int row)
{
    if (m_model.GameAt(row) != nullptr)
    {
        m_list->SetCurrentRow(row);
        Close(GDEDialogResult::Ok);
    }
}

} // namespace RetroManager
