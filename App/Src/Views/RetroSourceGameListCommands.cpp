#include "Views/RetroSourceGameListCommands.h"

#include "Application/GDEEditorApplication.h"
#include "Application/GDEEditorMenus.h"
#include "Application/GDEJob.h"
#include "Application/GDEJobRunner.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroFilesSource.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroImageSource.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDObject.h"
#include "GDSelection.h"
#include "GameLists/SourceGameListReportText.h"
#include "GameLists/SourceGameListSnapshotBuilder.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/Jobs/SourceGameListJob.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The source the command works on: the first selected source (the one named when only one is selected); null for all.
const RetroFilesSource* SelectedSource(GDEEditorApplication& editor, bool& onlyImages)
{
    const RetroFilesSource* folder = nullptr;
    const RetroFilesSource* image = nullptr;
    for (GDObject* object : editor.Selection().Objects())
    {
        if (const auto* source = dynamic_cast<const RetroFolderSource*>(object); source != nullptr && folder == nullptr)
            folder = source;
        else if (const auto* other = dynamic_cast<const RetroImageSource*>(object); other != nullptr && image == nullptr)
            image = other;
    }
    onlyImages = folder == nullptr && image != nullptr;
    return folder != nullptr ? folder : image;
}

} // namespace

RetroSourceGameListCommands::RetroSourceGameListCommands(GDEEditorApplication& editor, RetroServiceCommands& services) : m_editor(editor), m_services(services)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    GDECommand* command = RetroCommandRegistration::Obtain(
        commands, std::string(WriteGamelistToSourceId), "Write Gamelist To Source",
        "Write a gamelist.xml for each system of the selected folder source (every folder source when none is selected) into its roms folder, from the "
        "project's games; an existing gamelist.xml is copied to gamelist.xml.bak the first time and replaced. A disk-image source is never written");
    command->Bind(this, &RetroSourceGameListCommands::WriteGamelistToSource, &RetroSourceGameListCommands::CanWriteGamelistToSource);
    if (GDEProjectTree* tree = editor.ProjectTree())
        tree->AddContextCommand(std::string(WriteGamelistToSourceId), std::string(FolderSourceClassName));
    editor.Application().Jobs().JobFinished.Connect(this, &RetroSourceGameListCommands::OnJobFinished);
}

RetroSourceGameListCommands::~RetroSourceGameListCommands() = default;

void RetroSourceGameListCommands::BuildMenu(GDEMenuModel& model) const
{
    model.AddCommand(std::string(WriteGamelistToSourceId));
}

bool RetroSourceGameListCommands::CanWriteGamelistToSource() const
{
    return m_services.IsIdle() && m_question == nullptr && m_job == nullptr && DisabledReason().empty();
}

std::string RetroSourceGameListCommands::DisabledReason() const
{
    bool onlyImages = false;
    const RetroFilesSource* source = SelectedSource(m_editor, onlyImages);
    if (onlyImages && source != nullptr)
        return "'" + source->Name() + "' is a disk image; only a folder source can be written";
    return {};
}

void RetroSourceGameListCommands::WriteGamelistToSource()
{
    if (!CanWriteGamelistToSource())
        return;
    bool onlyImages = false;
    const RetroFilesSource* source = SelectedSource(m_editor, onlyImages);
    std::expected<SourceGameListSnapshot, Error> snapshot = SourceGameListSnapshotBuilder::Build(
        *m_editor.Documents().Current(), source != nullptr ? source->Id() : UniqueId());
    if (!snapshot)
    {
        Log::Warning() << "Write Gamelist To Source: " << snapshot.error().ToString();
        m_editor.ShowStatusMessage("Write Gamelist To Source: " + snapshot.error().ToString());
        return;
    }
    m_snapshot = std::move(*snapshot);
    m_question = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), "Write Gamelist To Source",
                                                                                      GDEMessageIcon::Warning, SourceGameListReportText::Question(m_snapshot)));
    m_question->AddButton("Write", GDEDialogResult::Yes, true);
    m_question->AddButton("Cancel", GDEDialogResult::Cancel);
    m_question->Closed.Connect(this, &RetroSourceGameListCommands::OnQuestionAnswered);
    m_question->Open();
}

void RetroSourceGameListCommands::OnQuestionAnswered(GDEDialogResult result)
{
    m_question = nullptr;
    if (result == GDEDialogResult::Yes)
        Start();
    else
        m_snapshot = {};
}

void RetroSourceGameListCommands::Start()
{
    auto job = std::make_unique<SourceGameListJob>(std::move(m_snapshot));
    m_snapshot = {};
    m_job = job.get();
    Log::Info() << "Write Gamelist To Source: started";
    GDEProgressDialogOptions options;
    options.title = "Write Gamelist To Source";
    options.cancellable = true;
    options.size = {480.0f, 150.0f};
    m_progress = GDEProgressDialog::Run(m_editor.MainWindow(), m_editor.Application().Jobs(), std::move(job), options);
    m_progress->Closed.Connect(this, &RetroSourceGameListCommands::OnProgressClosed);
}

void RetroSourceGameListCommands::OnProgressClosed(GDEDialogResult result)
{
    (void)result;
    m_progress = nullptr;
}

void RetroSourceGameListCommands::OnJobFinished(GDEJob* job, bool cancelled)
{
    (void)cancelled;
    if (job == nullptr || job != m_job)
        return;
    const SourceGameListJob* finished = m_job;
    m_job = nullptr;
    const SourceGameListReport& report = finished->Runner().Report();
    std::string text;
    for (const std::string& line : SourceGameListReportText::Format(report))
        text += line + "\n";
    if (!text.empty())
        text.pop_back();
    RetroJobLog::WriteSummary(text);
    m_editor.ShowStatusMessage(SourceGameListReportText::Summary(report));
}

} // namespace RetroManager
