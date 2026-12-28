#pragma once

#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Imaging/MixPreviewGames.h"
#include "UniqueId.h"
#include "Views/RetroGameListModel.h"

namespace GenericData
{
class GDEButton;
class GDEListView;
class GDESearchField;
} // namespace GenericData

namespace RetroManager
{

// The dialog of the game picker of the mix editor: a search field over the list of a system's scraped games. A combo box with thousands of entries
// would be slow to open and impossible to scan, so the editor shows the chosen game on a button and opens this dialog instead: type a part of the
// name, choose with a double click or Return. Asynchronous like every dialog of the library: add it with GDEApplication::AddWindow, connect to Closed,
// Open(), and read SelectedGame() inside the slot.
class RetroGamePickerDialog : public GenericData::GDEDialog
{
public:
    RetroGamePickerDialog(GenericData::GDEWindow& parent, std::string title, std::vector<MixPreviewGame> games, const GenericData::UniqueId& current);
    ~RetroGamePickerDialog() override;

    // The selected game, or the null id.
    [[nodiscard]] GenericData::UniqueId SelectedGame() const;
    void SetSearchText(const std::string& text);
    bool SelectGame(const GenericData::UniqueId& id);

    [[nodiscard]] GenericData::GDESearchField* SearchField() const { return m_search; }
    [[nodiscard]] GenericData::GDEListView* List() const { return m_list; }
    [[nodiscard]] GenericData::GDEButton* OkButton() const { return m_ok; }
    [[nodiscard]] const RetroGameListModel& Model() const { return m_model; }

private:
    void OnSearchChanged(const std::string& text);
    void OnSelectionChanged();
    void OnRowActivated(int row);

    RetroGameListModel m_model;
    GenericData::GDESearchField* m_search = nullptr;
    GenericData::GDEListView* m_list = nullptr;
    GenericData::GDEButton* m_ok = nullptr;
};

} // namespace RetroManager
