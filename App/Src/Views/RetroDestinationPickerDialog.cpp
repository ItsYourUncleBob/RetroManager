#include "Views/RetroDestinationPickerDialog.h"

#include <memory>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEListView.h"

namespace RetroManager
{

using namespace GenericData;

RetroDestinationPickerDialog::RetroDestinationPickerDialog(GDEWindow& parent, const std::string& command, std::vector<RetroDestinationRow> destinations)
    : GDEDialog(parent, command, {520.0f, 320.0f}), m_model(std::move(destinations))
{
    auto body = std::make_unique<GDEWidget>("retroDestinationPickerBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    GDELabel* prompt = body->AddChild(std::make_unique<GDELabel>("Export to which destination?"));
    column->AddWidget(prompt, 0.0f);
    m_list = body->AddChild(std::make_unique<GDEListView>());
    column->AddWidget(m_list, 1.0f);
    m_list->SetSelectionMode(GDESelectionMode::Single);
    m_list->SetModel(&m_model);
    SetContent(std::move(body));
    m_list->SelectionChanged.Connect(this, &RetroDestinationPickerDialog::OnSelectionChanged);
    m_list->RowActivated.Connect(this, &RetroDestinationPickerDialog::OnRowActivated);
    m_ok = AddButton("OK", GDEDialogResult::Ok, true);
    AddButton("Cancel", GDEDialogResult::Cancel);
    if (m_model.RowCount() > 0)
        m_list->SetCurrentRow(0);
    OnSelectionChanged();
}

RetroDestinationPickerDialog::~RetroDestinationPickerDialog()
{
    m_list->SetModel(nullptr);
}

UniqueId RetroDestinationPickerDialog::Selected() const
{
    const std::vector<int> rows = m_list->SelectedRows();
    const RetroDestinationRow* row = rows.empty() ? nullptr : m_model.RowAt(rows.front());
    return row != nullptr ? row->id : UniqueId();
}

void RetroDestinationPickerDialog::SelectRow(int row)
{
    m_list->SetCurrentRow(row);
    OnSelectionChanged();
}

void RetroDestinationPickerDialog::OnSelectionChanged()
{
    m_ok->SetEnabled(!Selected().IsNull());
}

void RetroDestinationPickerDialog::OnRowActivated(int row)
{
    if (m_model.RowAt(row) != nullptr)
    {
        m_list->SetCurrentRow(row);
        Close(GDEDialogResult::Ok);
    }
}

} // namespace RetroManager
