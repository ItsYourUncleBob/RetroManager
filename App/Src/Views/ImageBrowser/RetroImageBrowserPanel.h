#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Browser/BrowserTaskState.h"
#include "Browser/ExportResult.h"
#include "GDTaskGroup.h"
#include "Models/GDETreeModel.h"
#include "Sources/DiskImage.h"
#include "Sources/MemFileTree.h"
#include "Views/ImageBrowser/RetroBrowserTreeModel.h"
#include "Views/ImageBrowser/RetroImageBrowserOptions.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDEButton;
class GDEEditorApplication;
class GDEFileDialog;
class GDELabel;
class GDESearchField;
class GDETreeView;
class GDEWorkerTask;
} // namespace GenericData

namespace RetroManager
{

class RetroBrowserPreview;
class RetroPartitionBar;

// The browser of one disk image (from the old BatoceraImageBrowser, DIInfoView and DriveBar): the partition bar with an information line,
// a lazy tree of the share's folders and files with size and date columns, a search field, a preview of the selected file, and the
// buttons Export File... and Export Directory....
//
// Everything that reads the image runs on the worker pool (opening it, listing a folder when it is expanded, indexing the whole image
// for the first search, decoding a picture, the export), and the answers arrive on the main thread; the window never waits for the image.
// A folder that has not been listed shows a "Loading..." row. An image that cannot be opened is shown as an error instead of the tree.
// The image is only read; exports never write into a folder source of the project (see ExportDestination).
//
// Exports run under the modal progress dialog (the user started them and the window should not change under them); listing, previews and
// the search index (which starts by itself when the user types) only show in the status bar and leave the window usable.
//
// The tasks belong to the panel's task group, so closing the panel cancels them and drops their answers.
class RetroImageBrowserPanel : public GenericData::GDEWidget
{
public:
    RetroImageBrowserPanel(GenericData::GDEEditorApplication& editor, RetroImageBrowserOptions options);
    ~RetroImageBrowserPanel() override;
    RetroImageBrowserPanel(const RetroImageBrowserPanel&) = delete;
    RetroImageBrowserPanel& operator=(const RetroImageBrowserPanel&) = delete;

    // --- state ---
    // The image is open and the tree is shown.
    bool IsOpen() const { return m_image != nullptr; }
    // The image could not be opened; ErrorText says why.
    bool HasFailed() const { return !m_error.empty(); }
    const std::string& ErrorText() const { return m_error; }
    const std::string& InfoText() const;
    // Worker tasks of this panel whose answer has not arrived yet.
    std::size_t PendingTasks() const { return m_tasks.OutstandingCount(); }
    // True when the whole image has been read for searching.
    bool IsIndexed() const { return m_index != nullptr; }

    // --- parts ---
    RetroPartitionBar* Bar() const { return m_bar; }
    GenericData::GDETreeView* Tree() const { return m_tree; }
    RetroBrowserTreeModel& Model() { return m_model; }
    GenericData::GDESearchField* Search() const { return m_search; }
    RetroBrowserPreview* Preview() const { return m_preview; }
    GenericData::GDEButton* ExportFileButton() const { return m_exportFile; }
    GenericData::GDEButton* ExportDirectoryButton() const { return m_exportDirectory; }
    const RetroImageBrowserOptions& Options() const { return m_options; }

    // The selected row's node when exactly one row is selected, else null.
    const RetroBrowserNode* SelectedNode() const;

    // --- exports (what the buttons start after their dialogs; also for the tests) ---
    // Exports the selected file to `destination` (the file to write). False, with the reason in LastRefusal(), when it is refused
    // (nothing selected, not a file, inside a folder source) .
    bool ExportFileTo(const std::filesystem::path& destination);
    // Exports the selected folder as `<destinationFolder>/<folder name>`.
    bool ExportDirectoryTo(const std::filesystem::path& destinationFolder);
    // Opens the platform dialogs (the buttons' action).
    void ChooseExportFile();
    void ChooseExportDirectory();
    const std::string& LastRefusal() const { return m_lastRefusal; }
    // The result of the last export that finished.
    const ExportResult& LastExport() const { return m_lastExport; }
    // The platform dialogs once they were used (tests drive their results).
    GenericData::GDEFileDialog* FileDialog() const { return m_fileDialog.get(); }
    GenericData::GDEFileDialog* FolderDialog() const { return m_folderDialog.get(); }

private:
    void BuildWidgets();
    void ShowFailure(const std::string& text);
    void OnTaskFinished(GenericData::GDWorkerTask& task);
    void OnOpened(class BrowserOpenTask& task);
    void OnListed(class BrowserListTask& task);
    void OnIndexed(class BrowserIndexTask& task);
    void OnPreviewed(class BrowserPreviewTask& task);
    void OnExported(class ExportTask& task);

    void OnSelectionChanged();
    void OnNodeExpanded(GenericData::GDETreeNodeId node);
    void OnSearchChanged(const std::string& text);
    void OnExportFileClicked() { ChooseExportFile(); }
    void OnExportDirectoryClicked() { ChooseExportDirectory(); }
    void OnFileChosen(const std::vector<std::filesystem::path>& paths);
    void OnFolderChosen(const std::vector<std::filesystem::path>& paths);

    bool StartFileExport(const std::string& sharePath, const std::string& name, const std::filesystem::path& destination);
    bool StartDirectoryExport(const std::string& sharePath, const std::string& name, const std::filesystem::path& destinationFolder);
    void StartIndex();
    void ApplySearch();
    void UpdateButtons();
    bool Refuse(const std::filesystem::path& destination);
    void Refused(const std::string& reason);
    void Submit(std::unique_ptr<GenericData::GDWorkerTask> task);
    // Starts the job that shows a task's progress: under a modal progress dialog with that title, or (an empty title) only in the status bar.
    void StartProgressJob(const std::string& label, const std::shared_ptr<BrowserTaskState>& state, const std::string& dialogTitle = {});

    GenericData::GDEEditorApplication& m_editor;
    RetroImageBrowserOptions m_options;
    GenericData::GDTaskGroup m_tasks;
    RetroBrowserTreeModel m_model;
    std::shared_ptr<const DiskImage> m_image;
    std::shared_ptr<const MemFileTree> m_index;
    std::shared_ptr<BrowserTaskState> m_indexState;
    std::vector<std::shared_ptr<BrowserTaskState>> m_states;
    std::string m_error;
    std::string m_info;
    std::uint64_t m_previewSerial = 0;
    std::string m_lastRefusal;
    ExportResult m_lastExport;
    std::unique_ptr<GenericData::GDEFileDialog> m_fileDialog;
    std::unique_ptr<GenericData::GDEFileDialog> m_folderDialog;
    std::string m_exportPath;
    std::string m_exportName;
    bool m_indexing = false;

    RetroPartitionBar* m_bar = nullptr;
    GenericData::GDELabel* m_infoLabel = nullptr;
    GenericData::GDELabel* m_errorLabel = nullptr;
    GenericData::GDEWidget* m_content = nullptr;
    GenericData::GDESearchField* m_search = nullptr;
    GenericData::GDETreeView* m_tree = nullptr;
    RetroBrowserPreview* m_preview = nullptr;
    GenericData::GDEButton* m_exportFile = nullptr;
    GenericData::GDEButton* m_exportDirectory = nullptr;
};

} // namespace RetroManager
