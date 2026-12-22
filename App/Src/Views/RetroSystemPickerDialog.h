#pragma once

#include <string>
#include <string_view>

#include "Dialogs/GDEDialog.h"
#include "Systems/RetroSystemTable.h"
#include "Views/RetroSystemListModel.h"

namespace GenericData
{
class GDEButton;
class GDEListView;
class GDESearchField;
} // namespace GenericData

namespace RetroManager
{

// The dialog of the system picker: a search field over a list of the table's systems ("Display Name (id)", sorted by display name).
// OK is enabled while a system is selected; a double click or Return on a row chooses it. Asynchronous like every dialog of the
// library: add it with GDEApplication::AddWindow, connect to Closed, Open(), and read SelectedId() inside the slot.
class RetroSystemPickerDialog : public GenericData::GDEDialog
{
public:
    // A dialog over `parent` for the systems of `table` (which must outlive it); the system with id `currentId`, when shown, starts selected.
    RetroSystemPickerDialog(GenericData::GDEWindow& parent, const RetroSystemTable& table, std::string_view currentId);
    ~RetroSystemPickerDialog() override;

    // The id of the selected system, empty when none is selected.
    std::string SelectedId() const;
    // Narrows the list (what typing in the search field does).
    void SetSearchText(const std::string& text);
    // Selects the row of an id in the shown rows; false when it is not shown.
    bool SelectId(std::string_view id);

    // The parts, for tests.
    GenericData::GDESearchField* SearchField() const { return m_search; }
    GenericData::GDEListView* List() const { return m_list; }
    GenericData::GDEButton* OkButton() const { return m_ok; }
    const RetroSystemListModel& Model() const { return m_model; }

private:
    void OnSearchChanged(const std::string& text);
    void OnSelectionChanged();
    void OnRowActivated(int row);

    RetroSystemListModel m_model;
    GenericData::GDESearchField* m_search = nullptr;
    GenericData::GDEListView* m_list = nullptr;
    GenericData::GDEButton* m_ok = nullptr;
};

} // namespace RetroManager
