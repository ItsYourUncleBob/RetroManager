#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Systems/RetroSystemInfo.h"

namespace GenericData
{
class GDECheckBox;
class GDEButton;
class GDELabel;
class GDESearchField;
} // namespace GenericData

namespace RetroManager
{

// The dialog of "Add Systems...": a check box for each given system (those the project does not have yet), grouped under their
// category and sorted by display name, above a search field that hides the systems that do not match. Ticks are kept while a search
// hides a system. OK is enabled while something is ticked. Asynchronous like every dialog of the library: add it with
// GDEApplication::AddWindow, connect to Closed, Open(), and read SelectedIds() inside the slot.
class RetroAddSystemsDialog : public GenericData::GDEDialog
{
public:
    // A dialog over `parent` offering `systems` (pointers into a table that must outlive the dialog), in the order given: the caller
    // passes them sorted by category and display name (RetroSystemAdder::MissingSystems).
    RetroAddSystemsDialog(GenericData::GDEWindow& parent, const std::vector<const RetroSystemInfo*>& systems);

    // The ids of every ticked system (also those a search hides), in list order.
    std::vector<std::string> SelectedIds() const;
    // The number of ticked systems.
    std::size_t SelectedCount() const;
    // The number of systems offered, and how many of them the search shows.
    std::size_t SystemCount() const { return m_entries.size(); }
    std::size_t VisibleCount() const;
    // The check box of a system id, or null.
    GenericData::GDECheckBox* CheckBoxFor(const std::string& id) const;
    // Narrows the list (what typing in the search field does).
    void SetSearchText(const std::string& text);
    // Ticks or unticks every system the search shows.
    void SetVisibleChecked(bool checked);

    // The parts, for tests.
    GenericData::GDESearchField* SearchField() const { return m_search; }
    GenericData::GDEButton* OkButton() const { return m_ok; }
    GenericData::GDEButton* SelectAllButton() const { return m_all; }
    GenericData::GDEButton* SelectNoneButton() const { return m_none; }
    GenericData::GDELabel* CountLabel() const { return m_count; }

private:
    struct Entry
    {
        const RetroSystemInfo* info = nullptr;
        GenericData::GDECheckBox* box = nullptr;
        GenericData::GDELabel* heading = nullptr; // the heading above this entry when it is the first of its category, else null
        std::size_t categoryFirst = 0;            // the index of the first entry of this entry's category
    };

    void OnSearchChanged(const std::string& text);
    void OnToggled(bool checked);
    void OnSelectAllClicked();
    void OnSelectNoneClicked();
    void RefreshCount();

    std::vector<Entry> m_entries;
    GenericData::GDESearchField* m_search = nullptr;
    GenericData::GDEButton* m_all = nullptr;
    GenericData::GDEButton* m_none = nullptr;
    GenericData::GDELabel* m_count = nullptr;
    GenericData::GDEButton* m_ok = nullptr;
    bool m_bulk = false;
};

} // namespace RetroManager
