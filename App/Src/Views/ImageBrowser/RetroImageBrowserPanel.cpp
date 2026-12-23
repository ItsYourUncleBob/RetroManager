#include "Views/ImageBrowser/RetroImageBrowserPanel.h"

#include <algorithm>
#include <format>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Application/GDEEditorStatusBar.h"
#include "Application/GDEJobRunner.h"
#include "Application/GDEWindow.h"
#include "Browser/BrowserFormat.h"
#include "Browser/BrowserIndexTask.h"
#include "Browser/BrowserListTask.h"
#include "Browser/BrowserOpenTask.h"
#include "Browser/BrowserPreviewTask.h"
#include "Browser/BrowserSearch.h"
#include "Browser/ExportDestination.h"
#include "Browser/ExportTask.h"
#include "Browser/PreviewClassifier.h"
#include "Dialogs/GDEFileDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Dialogs/GDEMessageDialog.h"
#include "GDWorkerPool.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Path.h"
#include "Views/ImageBrowser/RetroBrowserPreview.h"
#include "Views/ImageBrowser/RetroPartitionBar.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/Jobs/RetroProgressJob.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDESearchField.h"
#include "Widgets/GDESplitter.h"
#include "Widgets/GDETreeView.h"

namespace RetroManager
{

using namespace GenericData;

RetroImageBrowserPanel::RetroImageBrowserPanel(GDEEditorApplication& editor, RetroImageBrowserOptions options)
    : GDEWidget("imageBrowser"), m_editor(editor), m_options(std::move(options))
{
    BuildWidgets();
    m_tasks.TaskFinished.Connect(this, &RetroImageBrowserPanel::OnTaskFinished);
    m_info = "Opening the image...";
    m_infoLabel->SetText(m_info);
    Submit(std::make_unique<BrowserOpenTask>(m_options.imagePath));
}

RetroImageBrowserPanel::~RetroImageBrowserPanel()
{
    // The workers stop at their next block; their answers are dropped with the group.
    for (const auto& state : m_states)
        state->cancel = true;
    m_tree->SetModel(nullptr); // the model is a member and goes before the tree child
}

void RetroImageBrowserPanel::BuildWidgets()
{
    auto columnLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = columnLayout.get();
    SetLayout(std::move(columnLayout));

    auto bar = std::make_unique<RetroPartitionBar>();
    m_bar = bar.get();
    column->AddWidget(AddChild(std::move(bar)), 0.0f);

    auto info = std::make_unique<GDELabel>();
    m_infoLabel = info.get();
    m_infoLabel->SetColorToken("@TextMuted");
    column->AddWidget(AddChild(std::move(info)), 0.0f);

    auto error = std::make_unique<GDELabel>();
    m_errorLabel = error.get();
    m_errorLabel->SetColorToken("@Error");
    m_errorLabel->SetWordWrap(true);
    m_errorLabel->SetVisible(false);
    column->AddWidget(AddChild(std::move(error)), 0.0f);

    auto content = std::make_unique<GDESplitter>(GDEOrientation::Horizontal);
    GDESplitter* splitter = content.get();
    m_content = content.get();
    column->AddWidget(AddChild(std::move(content)), 1.0f);

    // Left: the search field above the tree.
    auto left = std::make_unique<GDEWidget>("browserLeft");
    auto leftLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* leftColumn = leftLayout.get();
    leftColumn->SetMargins(GDEInsets{0.0f, 0.0f, 0.0f, 0.0f});
    left->SetLayout(std::move(leftLayout));
    auto search = std::make_unique<GDESearchField>();
    m_search = search.get();
    m_search->SetPlaceholder("Search names in the whole image");
    leftColumn->AddWidget(left->AddChild(std::move(search)), 0.0f);
    auto tree = std::make_unique<GDETreeView>();
    m_tree = tree.get();
    m_tree->SetModel(&m_model);
    leftColumn->AddWidget(left->AddChild(std::move(tree)), 1.0f);
    splitter->AddWidget(std::move(left), 3.0f);

    // Right: the preview above the export buttons.
    auto right = std::make_unique<GDEWidget>("browserRight");
    auto rightLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* rightColumn = rightLayout.get();
    rightColumn->SetMargins(GDEInsets{0.0f, 0.0f, 0.0f, 0.0f});
    right->SetLayout(std::move(rightLayout));
    auto preview = std::make_unique<RetroBrowserPreview>();
    m_preview = preview.get();
    rightColumn->AddWidget(right->AddChild(std::move(preview)), 1.0f);
    auto buttons = std::make_unique<GDEWidget>("browserButtons");
    auto buttonLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* buttonRow = buttonLayout.get();
    buttonRow->SetMargins(GDEInsets{0.0f, 0.0f, 0.0f, 0.0f});
    buttons->SetLayout(std::move(buttonLayout));
    auto exportFile = std::make_unique<GDEButton>("Export File...");
    m_exportFile = exportFile.get();
    m_exportFile->SetEnabled(false);
    m_exportFile->SetToolTip("Save the selected file out of the image");
    buttonRow->AddWidget(buttons->AddChild(std::move(exportFile)), 0.0f);
    auto exportDirectory = std::make_unique<GDEButton>("Export Directory...");
    m_exportDirectory = exportDirectory.get();
    m_exportDirectory->SetEnabled(false);
    m_exportDirectory->SetToolTip("Save the selected folder with everything in it out of the image");
    buttonRow->AddWidget(buttons->AddChild(std::move(exportDirectory)), 0.0f);
    buttonRow->AddStretch();
    rightColumn->AddWidget(right->AddChild(std::move(buttons)), 0.0f);
    splitter->AddWidget(std::move(right), 2.0f);

    m_tree->SelectionChanged.Connect(this, &RetroImageBrowserPanel::OnSelectionChanged);
    m_tree->Expanded.Connect(this, &RetroImageBrowserPanel::OnNodeExpanded);
    m_search->SearchChanged.Connect(this, &RetroImageBrowserPanel::OnSearchChanged);
    m_exportFile->Clicked.Connect(this, &RetroImageBrowserPanel::OnExportFileClicked);
    m_exportDirectory->Clicked.Connect(this, &RetroImageBrowserPanel::OnExportDirectoryClicked);
}

const std::string& RetroImageBrowserPanel::InfoText() const
{
    return m_info;
}

void RetroImageBrowserPanel::Submit(std::unique_ptr<GDWorkerTask> task)
{
    m_editor.Application().Workers().Submit(std::move(task), &m_tasks);
}

void RetroImageBrowserPanel::StartProgressJob(const std::string& label, const std::shared_ptr<BrowserTaskState>& state, const std::string& dialogTitle)
{
    m_states.push_back(state);
    auto job = std::make_unique<RetroProgressJob>(label, state);
    if (dialogTitle.empty())
    {
        m_editor.Application().Jobs().Start(std::move(job));
        return;
    }
    // A long task the user started: the progress dialog locks the window until it is over (Cancel stops it).
    GDEProgressDialogOptions options;
    options.title = dialogTitle;
    options.cancellable = true;
    GDEProgressDialog::Run(m_editor.MainWindow(), m_editor.Application().Jobs(), std::move(job), options);
}

// --- answers of the workers ----------------------------------------------------------------------------------

void RetroImageBrowserPanel::OnTaskFinished(GDWorkerTask& task)
{
    if (auto* open = dynamic_cast<BrowserOpenTask*>(&task))
        OnOpened(*open);
    else if (auto* list = dynamic_cast<BrowserListTask*>(&task))
        OnListed(*list);
    else if (auto* index = dynamic_cast<BrowserIndexTask*>(&task))
        OnIndexed(*index);
    else if (auto* preview = dynamic_cast<BrowserPreviewTask*>(&task))
        OnPreviewed(*preview);
    else if (auto* exported = dynamic_cast<ExportTask*>(&task))
        OnExported(*exported);
}

void RetroImageBrowserPanel::ShowFailure(const std::string& text)
{
    m_error = text;
    m_info.clear();
    m_infoLabel->SetText({});
    m_errorLabel->SetText(text);
    m_errorLabel->SetVisible(true);
    m_content->SetVisible(false);
    m_bar->SetVisible(false);
    InvalidateLayout();
}

void RetroImageBrowserPanel::OnOpened(BrowserOpenTask& task)
{
    if (task.GetState() != GDWorkerTask::State::Succeeded)
    {
        ShowFailure(task.GetState() == GDWorkerTask::State::Failed ? "The image could not be opened: " + task.FailureMessage() : "Opening the image was cancelled");
        return;
    }
    auto& result = task.Result();
    if (!result)
    {
        const std::string text = std::format("Cannot open the image '{}': {}", GenericData::Path::ToUtf8(m_options.imagePath), result.error().ToString());
        Log::Error() << text;
        ShowFailure(text);
        return;
    }
    m_image = *result;
    const GptPartition& share = m_image->SharePartition();
    m_bar->SetPartitions(m_image->Gpt().Partitions(), static_cast<int>(share.slot));
    m_info = BrowserFormat::ImageInfo(GenericData::Path::ToUtf8(m_options.imagePath.filename()), m_image->ImageSize(), m_image->Gpt().DiskGuid(), m_image->Gpt().UsedBackup());
    m_infoLabel->SetText(m_info);
    // The root folder is listed at once; the other folders when they are expanded.
    const std::string root = m_model.BeginLoad(0);
    if (!root.empty())
        Submit(std::make_unique<BrowserListTask>(m_image, root, 0));
    InvalidateLayout();
}

void RetroImageBrowserPanel::OnListed(BrowserListTask& task)
{
    if (task.GetState() != GDWorkerTask::State::Succeeded)
    {
        std::expected<std::vector<FileEntry>, Error> failed = std::unexpected(Error(task.GetState() == GDWorkerTask::State::Failed ? task.FailureMessage() : "cancelled"));
        m_model.ApplyListing(task.Node(), std::move(failed));
        return;
    }
    m_model.ApplyListing(task.Node(), std::move(task.Result()));
}

void RetroImageBrowserPanel::OnNodeExpanded(GDETreeNodeId node)
{
    if (m_image == nullptr || m_model.IsSearching())
        return;
    const std::string path = m_model.BeginLoad(node);
    if (!path.empty())
        Submit(std::make_unique<BrowserListTask>(m_image, path, node));
}

// --- selection and preview -------------------------------------------------------------------------------------

const RetroBrowserNode* RetroImageBrowserPanel::SelectedNode() const
{
    const std::vector<GDETreeNodeId> selected = m_tree->SelectedNodes();
    if (selected.size() != 1)
        return nullptr;
    const RetroBrowserNode* node = m_model.Find(selected.front());
    return node != nullptr && !node->isPlaceholder ? node : nullptr;
}

void RetroImageBrowserPanel::UpdateButtons()
{
    const RetroBrowserNode* node = SelectedNode();
    m_exportFile->SetEnabled(node != nullptr && node->entry.kind == FileKind::File);
    m_exportDirectory->SetEnabled(node != nullptr && node->entry.kind == FileKind::Directory && !node->entry.isSymlink);
}

void RetroImageBrowserPanel::OnSelectionChanged()
{
    UpdateButtons();
    ++m_previewSerial;
    const RetroBrowserNode* node = SelectedNode();
    if (node == nullptr)
    {
        m_preview->SetDetails({});
        m_preview->ShowMessage("Select a file to see it here");
        return;
    }
    m_preview->SetDetails(BrowserFormat::EntryDetails(node->entry, node->path));
    if (node->entry.kind != FileKind::File)
    {
        m_preview->ShowMessage(node->entry.kind == FileKind::Directory ? "A folder" : "No preview for this entry");
        return;
    }
    const PreviewKind kind = PreviewClassifier::Classify(node->entry.name);
    if (kind == PreviewKind::Other)
    {
        m_preview->ShowMessage("No preview for this kind of file");
        return;
    }
    m_preview->ShowMessage("Loading the preview...");
    Submit(std::make_unique<BrowserPreviewTask>(m_image, node->path, node->entry.size, kind, m_previewSerial));
}

void RetroImageBrowserPanel::OnPreviewed(BrowserPreviewTask& task)
{
    if (task.Serial() != m_previewSerial)
        return;
    if (task.GetState() != GDWorkerTask::State::Succeeded)
    {
        if (task.GetState() == GDWorkerTask::State::Failed)
            m_preview->ShowMessage("The preview failed: " + task.FailureMessage());
        return;
    }
    BrowserPreviewResult& result = task.Result();
    if (!result.error.empty())
    {
        m_preview->ShowMessage("No preview: " + result.error);
        return;
    }
    if (result.kind == PreviewKind::Image && result.image != nullptr)
    {
        m_preview->ShowImage(result.image);
        const RetroBrowserNode* node = SelectedNode();
        if (node != nullptr)
            m_preview->SetDetails(BrowserFormat::EntryDetails(node->entry, node->path) + std::format("\nPicture: {} x {} pixels", result.imageWidth, result.imageHeight));
    }
    else if (result.kind == PreviewKind::Text)
    {
        if (result.binary)
            m_preview->ShowMessage("Not a text file");
        else
            m_preview->ShowText(result.truncated ? result.text + std::format("\n\n... (the first {} of the file)", BrowserFormat::Size(result.text.size())) : result.text);
    }
}

// --- search ------------------------------------------------------------------------------------------------------

void RetroImageBrowserPanel::OnSearchChanged(const std::string& text)
{
    if (m_image == nullptr)
        return;
    if (text.empty())
    {
        m_model.ClearSearch();
        return;
    }
    if (m_index != nullptr)
    {
        ApplySearch();
        return;
    }
    m_model.SetSearchMessage("Reading the whole image so that all of it can be searched...");
    if (!m_indexing)
        StartIndex();
}

void RetroImageBrowserPanel::StartIndex()
{
    m_indexing = true;
    m_indexState = std::make_shared<BrowserTaskState>();
    StartProgressJob("Reading the folders of " + m_options.title + " for the search", m_indexState);
    Submit(std::make_unique<BrowserIndexTask>(m_image, m_indexState));
}

void RetroImageBrowserPanel::OnIndexed(BrowserIndexTask& task)
{
    m_indexing = false;
    m_indexState.reset();
    auto& result = task.Result();
    if (task.GetState() != GDWorkerTask::State::Succeeded || !result)
    {
        const std::string why = task.GetState() == GDWorkerTask::State::Succeeded ? result.error().ToString() : "stopped";
        Log::Warning() << "Search index of '" << m_options.title << "': " << why;
        if (!m_search->Text().empty())
            m_model.SetSearchMessage("The whole image could not be read (" + why + "); change the search text to try again");
        return;
    }
    m_index = *result;
    if (!m_search->Text().empty())
        ApplySearch();
}

void RetroImageBrowserPanel::ApplySearch()
{
    const BrowserSearchResult found = BrowserSearch::Find(*m_index, m_search->Text());
    m_model.SetSearchResults(found.hits, found.totalMatches);
}

// --- exports ------------------------------------------------------------------------------------------------------

void RetroImageBrowserPanel::Refused(const std::string& reason)
{
    m_lastRefusal = reason;
    Log::Error() << reason;
    m_editor.ShowStatusMessage("Export refused");
    GDEWindow& parent = m_editor.MainWindow();
    auto* dialog = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(parent, "Export", GDEMessageIcon::Error, reason));
    dialog->AddButton("OK", GDEDialogResult::Ok, true);
    dialog->Open();
}

bool RetroImageBrowserPanel::Refuse(const std::filesystem::path& destination)
{
    const std::string reason = ExportDestination::Refusal(destination, m_options.protectedFolders);
    if (reason.empty())
        return false;
    Refused(reason);
    return true;
}

bool RetroImageBrowserPanel::StartFileExport(const std::string& sharePath, const std::string& name, const std::filesystem::path& destination)
{
    m_lastRefusal.clear();
    if (Refuse(destination))
        return false;
    auto state = std::make_shared<BrowserTaskState>();
    StartProgressJob("Exporting " + name, state, "Export File");
    Submit(ExportTask::ForFile(m_image, sharePath, destination, state));
    return true;
}

bool RetroImageBrowserPanel::StartDirectoryExport(const std::string& sharePath, const std::string& name, const std::filesystem::path& destinationFolder)
{
    m_lastRefusal.clear();
    if (Refuse(destinationFolder))
        return false;
    auto state = std::make_shared<BrowserTaskState>();
    StartProgressJob("Exporting folder " + name, state, "Export Folder");
    Submit(ExportTask::ForDirectory(m_image, sharePath, destinationFolder, name, state));
    return true;
}

bool RetroImageBrowserPanel::ExportFileTo(const std::filesystem::path& destination)
{
    const RetroBrowserNode* node = SelectedNode();
    if (m_image == nullptr || node == nullptr || node->entry.kind != FileKind::File)
    {
        m_lastRefusal = "Select a file first";
        return false;
    }
    return StartFileExport(node->path, node->entry.name, destination);
}

bool RetroImageBrowserPanel::ExportDirectoryTo(const std::filesystem::path& destinationFolder)
{
    const RetroBrowserNode* node = SelectedNode();
    if (m_image == nullptr || node == nullptr || node->entry.kind != FileKind::Directory)
    {
        m_lastRefusal = "Select a folder first";
        return false;
    }
    return StartDirectoryExport(node->path, node->entry.name, destinationFolder);
}

void RetroImageBrowserPanel::ChooseExportFile()
{
    const RetroBrowserNode* node = SelectedNode();
    if (m_image == nullptr || node == nullptr || node->entry.kind != FileKind::File)
        return;
    m_exportPath = node->path;
    m_exportName = node->entry.name;
    m_fileDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::SaveFile);
    m_fileDialog->SetTitle("Export " + m_exportName);
    m_fileDialog->SetDefaultName(m_exportName);
    m_fileDialog->Accepted.Connect(this, &RetroImageBrowserPanel::OnFileChosen);
    m_fileDialog->Open(&m_editor.MainWindow());
}

void RetroImageBrowserPanel::ChooseExportDirectory()
{
    const RetroBrowserNode* node = SelectedNode();
    if (m_image == nullptr || node == nullptr || node->entry.kind != FileKind::Directory)
        return;
    m_exportPath = node->path;
    m_exportName = node->entry.name;
    m_folderDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::Folder);
    m_folderDialog->SetTitle("Export the folder " + m_exportName + " into");
    m_folderDialog->Accepted.Connect(this, &RetroImageBrowserPanel::OnFolderChosen);
    m_folderDialog->Open(&m_editor.MainWindow());
}

void RetroImageBrowserPanel::OnFileChosen(const std::vector<std::filesystem::path>& paths)
{
    if (!paths.empty() && !m_exportPath.empty())
        StartFileExport(m_exportPath, m_exportName, paths.front());
}

void RetroImageBrowserPanel::OnFolderChosen(const std::vector<std::filesystem::path>& paths)
{
    if (!paths.empty() && !m_exportPath.empty())
        StartDirectoryExport(m_exportPath, m_exportName, paths.front());
}

void RetroImageBrowserPanel::OnExported(ExportTask& task)
{
    if (task.GetState() == GDWorkerTask::State::Succeeded)
        m_lastExport = task.Result();
    else
    {
        m_lastExport = ExportResult{};
        m_lastExport.failed = true;
        m_lastExport.error = task.GetState() == GDWorkerTask::State::Failed ? task.FailureMessage() : "cancelled";
    }
    RetroJobLog::WriteSummary(m_lastExport.SummaryText());
    m_editor.ShowStatusMessage(m_lastExport.cancelled ? "Export cancelled" : m_lastExport.failed ? "Export failed" : std::format("Exported {} file(s)", m_lastExport.filesWritten));
}

} // namespace RetroManager
