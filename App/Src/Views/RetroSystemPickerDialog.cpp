#include "Views/RetroSystemPickerDialog.h"

#include <memory>
#include <utility>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEListView.h"
#include "Widgets/GDESearchField.h"

namespace RetroManager
{

using namespace GenericData;

RetroSystemPickerDialog::RetroSystemPickerDialog(GDEWindow& parent, const RetroSystemTable& table, std::string_view currentId)
    : GDEDialog(parent, "Choose System", {420.0f, 460.0f}), m_model(table)
{
    auto body = std::make_unique<GDEWidget>("retroSystemPickerBody");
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
    m_search->SearchChanged.Connect(this, &RetroSystemPickerDialog::OnSearchChanged);
    m_list->SelectionChanged.Connect(this, &RetroSystemPickerDialog::OnSelectionChanged);
    m_list->RowActivated.Connect(this, &RetroSystemPickerDialog::OnRowActivated);
    m_ok = AddButton("OK", GDEDialogResult::Ok, true);
    AddButton("Cancel", GDEDialogResult::Cancel);
    SelectId(currentId);
    OnSelectionChanged();
}

RetroSystemPickerDialog::~RetroSystemPickerDialog()
{
    m_list->SetModel(nullptr);
}

std::string RetroSystemPickerDialog::SelectedId() const
{
    const std::vector<int> rows = m_list->SelectedRows();
    const RetroSystemInfo* info = rows.empty() ? nullptr : m_model.InfoAt(rows.front());
    return info != nullptr ? info->id : std::string();
}

void RetroSystemPickerDialog::SetSearchText(const std::string& text)
{
    m_search->SetText(text);
}

bool RetroSystemPickerDialog::SelectId(std::string_view id)
{
    const int row = id.empty() ? -1 : m_model.RowOfId(id);
    if (row < 0)
        return false;
    m_list->SetCurrentRow(row);
    return true;
}

void RetroSystemPickerDialog::OnSearchChanged(const std::string& text)
{
    const std::string keep = SelectedId();
    m_model.SetFilter(text);
    if (!SelectId(keep) && m_model.RowCount() > 0)
        m_list->SetCurrentRow(0);
    OnSelectionChanged();
}

void RetroSystemPickerDialog::OnSelectionChanged()
{
    m_ok->SetEnabled(!SelectedId().empty());
}

void RetroSystemPickerDialog::OnRowActivated(int row)
{
    if (m_model.InfoAt(row) != nullptr)
    {
        m_list->SetCurrentRow(row);
        Close(GDEDialogResult::Ok);
    }
}

} // namespace RetroManager
