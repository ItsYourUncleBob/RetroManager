#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Dialogs/GDEFileDialog.h"
#include "Import/Legacy/LegacyImportRequest.h"

namespace GenericData
{
class GDEButton;
class GDEEditorApplication;
class GDELabel;
class GDETextField;
} // namespace GenericData

namespace RetroManager
{

// Import Legacy Project: the files of the old tools (a `.batoceraproj` and, if there is one, a `.scraperproj`), the folder of the new project and
// its name. Import checks the answers the way the import will (LegacyImportRunner::Validate: the files exist and have the right extension, the
// name is a file name, the folder is new or empty, holds no project and is not the folder of an old file); a problem is shown in the dialog and
// logged, and the dialog stays open. Ok means `Request()` is ready. Asynchronous like every dialog: add it with GDEApplication::AddWindow, connect to
// Closed and Open.
class RetroLegacyImportDialog : public GenericData::GDEDialog
{
public:
    explicit RetroLegacyImportDialog(GenericData::GDEEditorApplication& editor);
    ~RetroLegacyImportDialog() override;

    [[nodiscard]] GenericData::GDETextField* GamesField() const { return m_games; }
    [[nodiscard]] GenericData::GDETextField* ScraperField() const { return m_scraper; }
    [[nodiscard]] GenericData::GDETextField* FolderField() const { return m_folder; }
    [[nodiscard]] GenericData::GDETextField* NameField() const { return m_name; }
    [[nodiscard]] GenericData::GDEButton* GamesBrowseButton() const { return m_gamesBrowse; }
    [[nodiscard]] GenericData::GDEButton* ScraperBrowseButton() const { return m_scraperBrowse; }
    [[nodiscard]] GenericData::GDEButton* FolderBrowseButton() const { return m_folderBrowse; }
    [[nodiscard]] GenericData::GDEButton* ImportButton() const { return m_import; }
    [[nodiscard]] GenericData::GDEButton* CancelImportButton() const { return m_cancel; }
    [[nodiscard]] GenericData::GDELabel* ErrorLabel() const { return m_error; }
    [[nodiscard]] GenericData::GDEFileDialog* FileDialog() const { return m_fileDialog.get(); }

    // What the fields say, as the import wants it.
    [[nodiscard]] LegacyImportRequest CurrentRequest() const;
    // What Import answered with; valid after Closed(Ok).
    [[nodiscard]] const LegacyImportRequest& Request() const { return m_request; }

    // The three Browse... buttons.
    void BrowseGames();
    void BrowseScraper();
    void BrowseFolder();
    // What the Import button does: checks the fields and closes with Ok, or shows the problem and stays open. Returns whether it closed.
    bool Accept();

private:
    enum class Target
    {
        Games,
        Scraper,
        Folder
    };

    void OnBrowseGames() { BrowseGames(); }
    void OnBrowseScraper() { BrowseScraper(); }
    void OnBrowseFolder() { BrowseFolder(); }
    void OnImportClicked() { (void)Accept(); }
    void OnFileChosen(const std::vector<std::filesystem::path>& files);
    void OnFileCancelled() {}
    void OnTextChanged(const std::string& text);
    void Browse(Target target);

    GenericData::GDEEditorApplication& m_editor;
    GenericData::GDETextField* m_games = nullptr;
    GenericData::GDETextField* m_scraper = nullptr;
    GenericData::GDETextField* m_folder = nullptr;
    GenericData::GDETextField* m_name = nullptr;
    GenericData::GDEButton* m_gamesBrowse = nullptr;
    GenericData::GDEButton* m_scraperBrowse = nullptr;
    GenericData::GDEButton* m_folderBrowse = nullptr;
    GenericData::GDEButton* m_import = nullptr;
    GenericData::GDEButton* m_cancel = nullptr;
    GenericData::GDELabel* m_error = nullptr;
    std::unique_ptr<GenericData::GDEFileDialog> m_fileDialog;
    Target m_target = Target::Games;
    bool m_nameTyped = false;
    LegacyImportRequest m_request;
};

} // namespace RetroManager
