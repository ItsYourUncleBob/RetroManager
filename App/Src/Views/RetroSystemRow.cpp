#include "Views/RetroSystemRow.h"

#include <memory>
#include <string>
#include <utility>

#include "Application/GDEApplication.h"
#include "Binding/GDESelectionBinder.h"
#include "GDObject.h"
#include "Log.h"
#include "Systems/RetroSystemLabels.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroSystemPickerDialog.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDETextField.h"

namespace RetroManager
{

using namespace GenericData;

RetroSystemRow::RetroSystemRow(GDESelectionBinder& binder, GDEBoundProperty property, bool compact)
    : GDERowWidget(binder, std::move(property), compact)
{
    m_field = AddControl(std::make_unique<GDETextField>(), 1.0f);
    if (RetroSystemTableService::HasTable())
    {
        m_field->SetReadOnly(true);
        m_pick = AddControl(std::make_unique<GDEButton>(std::string(), "arrow_drop_down"));
        m_pick->SetToolTip("Choose the system from the system table");
        m_pick->Clicked.Connect(this, &RetroSystemRow::OnPickClicked);
    }
    else
    {
        m_field->SetToolTip("The system-table id (for example snes). The system table could not be loaded, so ids are typed here");
        m_field->EditingFinished.Connect(this, &RetroSystemRow::OnEditingFinished);
    }
}

RetroSystemRow::~RetroSystemRow()
{
    CloseDialogs();
}

void RetroSystemRow::CloseDialogs()
{
    if (m_picker != nullptr)
    {
        m_closed.Disconnect();
        m_picker->Close(GDEDialogResult::Cancel);
        m_picker = nullptr;
    }
}

void RetroSystemRow::OnShowValue(const Value& value)
{
    const std::string* text = value.TryAs<std::string>();
    m_current = text != nullptr ? *text : std::string();
    if (value.IsMultiple())
    {
        m_field->SetText("(multiple values)");
    }
    else if (m_pick != nullptr)
    {
        m_field->SetText(RetroSystemLabels::Label(RetroSystemTableService::Table(), m_current));
    }
    else
    {
        m_field->SetText(m_current);
    }
    m_field->SetReadOnly(m_pick != nullptr || IsReadOnly());
    if (m_pick != nullptr)
        m_pick->SetEnabled(!IsReadOnly());
}

void RetroSystemRow::OnPickClicked()
{
    OpenPicker();
}

void RetroSystemRow::OnEditingFinished()
{
    if (!IsRefreshing())
        Commit(Value::From(m_field->Text()));
}

void RetroSystemRow::OpenPicker()
{
    if (m_picker != nullptr || m_pick == nullptr || IsReadOnly() || Window() == nullptr)
        return;
    m_pickerObjects = Binder().Objects();
    m_picker = GDEApplication::Instance().AddWindow(
        std::make_unique<RetroSystemPickerDialog>(*Window(), RetroSystemTableService::Table(), m_current));
    m_closed = m_picker->Closed.Connect(this, &RetroSystemRow::OnPickerClosed);
    m_picker->Open();
}

void RetroSystemRow::OnPickerClosed(GDEDialogResult result)
{
    RetroSystemPickerDialog* picker = m_picker;
    m_picker = nullptr;
    if (result != GDEDialogResult::Ok || picker == nullptr)
        return;
    if (Binder().Objects() != m_pickerObjects)
    {
        Log::Debug() << "'" << Property().name << "': the selection changed while the picker was open, so nothing was written";
        return;
    }
    const std::string id = picker->SelectedId();
    if (!id.empty() && id != m_current)
        Commit(Value::From(id));
}

} // namespace RetroManager
