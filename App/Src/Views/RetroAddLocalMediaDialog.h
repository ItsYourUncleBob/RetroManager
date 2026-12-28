#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "Dialogs/GDEDialog.h"
#include "Dialogs/GDEFileDialog.h"
#include "Scraper/Media/MediaSelection.h"
#include "Signals.h"
#include "UniqueId.h"

namespace GenericData
{
class GDDocument;
class GDEButton;
class GDECheckBox;
class GDEDropdown;
class GDEEditorApplication;
class GDELabel;
class GDETextField;
} // namespace GenericData

namespace RetroManager
{

// Add Local Media: a picture from the person's own folders as a NEW media node of a type the game (or the system) has no node for yet. The dialog
// lists only those types (LocalMedia::MissingGameTypes / MissingSystemTypes), a file field with Browse..., a "Make preferred" check box, Add and
// Cancel. Add goes through LocalMedia::AddGameMedia / AddSystemMedia (the file is referenced in place; one undo step; Undo removes the node) and closes
// the dialog. An error (a file that is missing, not an image, inside the scrape cache's own folders, a cache in use ...) is shown in the dialog,
// logged, and the dialog stays open. A game or system that has a node of every type leaves the dialog with nothing to choose and Add disabled.
//
// Asynchronous like every dialog: add it with GDEApplication::AddWindow, connect to Closed and Open. Ok means a node was added (`Added()`).
class RetroAddLocalMediaDialog : public GenericData::GDEDialog
{
public:
    // The RetroGame, or (isSystem) the RetroSystem, with this id.
    RetroAddLocalMediaDialog(GenericData::GDEEditorApplication& editor, const GenericData::UniqueId& ownerId, bool isSystem);
    ~RetroAddLocalMediaDialog() override;

    // The words of the types offered, in the order of the chooser.
    [[nodiscard]] const std::vector<std::string>& TypeNames() const { return m_typeNames; }
    [[nodiscard]] GenericData::GDEDropdown* TypeChooser() const { return m_type; }
    [[nodiscard]] GenericData::GDETextField* FileField() const { return m_file; }
    [[nodiscard]] GenericData::GDEButton* BrowseButton() const { return m_browse; }
    [[nodiscard]] GenericData::GDECheckBox* PreferredBox() const { return m_preferred; }
    [[nodiscard]] GenericData::GDEButton* AddMediaButton() const { return m_add; }
    [[nodiscard]] GenericData::GDEButton* CancelMediaButton() const { return m_cancel; }
    [[nodiscard]] GenericData::GDELabel* ErrorLabel() const { return m_error; }
    [[nodiscard]] GenericData::GDEFileDialog* FileDialog() const { return m_fileDialog.get(); }
    // What Add made, once it did.
    [[nodiscard]] const std::optional<SelectionResult>& Added() const { return m_added; }

    // Opens the platform's file dialog (images first); the answer fills the file field.
    void Browse();
    // Adds the media (what the Add button does); false, with the error shown, when it could not.
    bool Add();

private:
    void OnBrowseClicked() { Browse(); }
    void OnAddClicked() { (void)Add(); }
    void OnFileChosen(const std::vector<std::filesystem::path>& files);
    void OnFileCancelled() {}
    void OnTextChanged(const std::string& text);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void ShowError(const std::string& text);
    void UpdateButtons();

    GenericData::GDEEditorApplication& m_editor;
    GenericData::GDDocument* m_document = nullptr;
    GenericData::UniqueId m_ownerId;
    bool m_isSystem = false;
    std::vector<GameImageMediaType> m_gameTypes;
    std::vector<SystemImageMediaType> m_systemTypes;
    std::vector<std::string> m_typeNames;
    GenericData::GDEDropdown* m_type = nullptr;
    GenericData::GDETextField* m_file = nullptr;
    GenericData::GDEButton* m_browse = nullptr;
    GenericData::GDECheckBox* m_preferred = nullptr;
    GenericData::GDELabel* m_error = nullptr;
    GenericData::GDEButton* m_add = nullptr;
    GenericData::GDEButton* m_cancel = nullptr;
    std::unique_ptr<GenericData::GDEFileDialog> m_fileDialog;
    std::optional<SelectionResult> m_added;
};

} // namespace RetroManager
