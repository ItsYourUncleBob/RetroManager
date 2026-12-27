#pragma once

#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "UniqueId.h"
#include "Views/RetroDestinationListModel.h"

namespace GenericData
{
class GDEButton;
class GDEListView;
} // namespace GenericData

namespace RetroManager
{

// Asks which destination an export goes to, when the project has several and none is selected: a list of "Name (folder)". OK is enabled
// while one is selected; a double click or Return on a row chooses it. Asynchronous like every dialog of the library: add it with
// GDEApplication::AddWindow, connect to Closed, Open(), and read Selected() inside the slot.
class RetroDestinationPickerDialog : public GenericData::GDEDialog
{
public:
    RetroDestinationPickerDialog(GenericData::GDEWindow& parent, const std::string& command, std::vector<RetroDestinationRow> destinations);
    ~RetroDestinationPickerDialog() override;

    // The id of the selected destination; null when none is selected.
    GenericData::UniqueId Selected() const;
    // Selects a row (tests, and the first row at the start).
    void SelectRow(int row);

    GenericData::GDEListView* List() const { return m_list; }
    GenericData::GDEButton* OkButton() const { return m_ok; }
    const RetroDestinationListModel& Model() const { return m_model; }

private:
    void OnSelectionChanged();
    void OnRowActivated(int row);

    RetroDestinationListModel m_model;
    GenericData::GDEListView* m_list = nullptr;
    GenericData::GDEButton* m_ok = nullptr;
};

} // namespace RetroManager
