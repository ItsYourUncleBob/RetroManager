#pragma once

#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Properties/GDERowWidget.h"

namespace GenericData
{
class GDEButton;
class GDObject;
class GDETextField;
} // namespace GenericData

namespace RetroManager
{

class RetroSystemPickerDialog;

// The "RetroSystem" property widget: a string property holding a system-table id. With a system table loaded the row shows
// "Display Name (id)" (an id the table does not know as the raw id marked "(unknown system)") in a read-only field with a button that
// opens RetroSystemPickerDialog, a searchable list sorted by display name; choosing writes the id with one command. Without a table
// (it failed to load) the row is a plain text field for the id. Used as the row of RetroSystem.System and, through the list
// editor of the library, as the element row of lists of system ids. A list property itself gets the library's collection row.
class RetroSystemRow : public GenericData::GDERowWidget
{
public:
    RetroSystemRow(GenericData::GDESelectionBinder& binder, GenericData::GDEBoundProperty property, bool compact);
    // Closes a picker that is still open without writing anything.
    ~RetroSystemRow() override;

    // True when the row is the plain text field (no system table).
    bool IsPlainText() const { return m_pick == nullptr; }
    // The field: read-only with the label in picker mode, editable with the id in plain mode.
    GenericData::GDETextField* Field() const { return m_field; }
    // The picker button, null in plain mode.
    GenericData::GDEButton* PickButton() const { return m_pick; }
    // The open picker, or null.
    RetroSystemPickerDialog* Picker() const { return m_picker; }
    // Opens the picker on the current id (what the button does); nothing while it is open, the row is read-only or detached.
    void OpenPicker();
    // Cancels the open picker without writing anything.
    void CloseDialogs() override;

protected:
    void OnShowValue(const GenericData::Value& value) override;

private:
    void OnPickClicked();
    void OnPickerClosed(GenericData::GDEDialogResult result);
    void OnEditingFinished();

    GenericData::GDETextField* m_field = nullptr;
    GenericData::GDEButton* m_pick = nullptr;
    RetroSystemPickerDialog* m_picker = nullptr;
    GenericData::Connection m_closed;
    std::string m_current;
    // The objects the picker was opened for; a result is written only while the selection is still these.
    std::vector<GenericData::GDObject*> m_pickerObjects;
};

} // namespace RetroManager
