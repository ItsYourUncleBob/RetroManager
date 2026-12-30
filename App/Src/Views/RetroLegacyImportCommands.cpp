#include "Views/RetroLegacyImportCommands.h"

#include "Application/GDEEditorApplication.h"
#include "Application/GDEJob.h"
#include "Application/GDEEditorMenus.h"
#include "Application/GDEJobRunner.h"
#include "Commands/GDECommandRegistry.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "Import/Legacy/LegacyReportText.h"
#include "Log.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/Jobs/LegacyImportJob.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroLegacyImportDialog.h"

namespace RetroManager
{

using namespace GenericData;

RetroLegacyImportCommands::RetroLegacyImportCommands(GDEEditorApplication& editor) : m_editor(editor)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    GDECommand* command = RetroCommandRegistration::Obtain(commands, std::string(ImportLegacyProjectId), "Import Legacy Project...",
                                                           "Make a new project from the project files of the old BatoceraManager and RetroScraper tools; the old files are not changed");
    command->Bind(this, &RetroLegacyImportCommands::ImportLegacyProject, &RetroLegacyImportCommands::CanImportLegacyProject);
    // Beside New and Open: before Save, with a separator after.
    editor.Menus().AddCommand("File", std::string(ImportLegacyProjectId), GDEMenuPlace::Before, "File.Save");
    editor.Menus().AddSeparator("File", GDEMenuPlace::Before, "File.Save");
    editor.Application().Jobs().JobFinished.Connect(this, &RetroLegacyImportCommands::OnJobFinished);
}

RetroLegacyImportCommands::~RetroLegacyImportCommands() = default;

bool RetroLegacyImportCommands::CanImportLegacyProject() const
{
    return m_dialog == nullptr && m_job == nullptr;
}

void RetroLegacyImportCommands::ImportLegacyProject()
{
    if (!CanImportLegacyProject())
        return;
    if (!RetroSystemTableService::HasTable())
    {
        Log::Error() << "Import Legacy Project: the system table is not loaded, so systems cannot be recognised";
        m_editor.ShowStatusMessage("Import Legacy Project: the system table is not loaded");
        return;
    }
    auto dialog = std::make_unique<RetroLegacyImportDialog>(m_editor);
    m_dialog = dialog.get();
    dialog->Closed.Connect(this, &RetroLegacyImportCommands::OnDialogClosed);
    m_editor.Application().AddWindow(std::move(dialog));
    m_dialog->Open();
}

void RetroLegacyImportCommands::OnDialogClosed(GDEDialogResult result)
{
    RetroLegacyImportDialog* dialog = m_dialog;
    m_dialog = nullptr;
    if (result == GDEDialogResult::Ok && dialog != nullptr)
        StartImport(dialog->Request());
}

bool RetroLegacyImportCommands::StartImport(const LegacyImportRequest& request)
{
    if (m_job != nullptr)
        return false;
    m_request = request;
    auto job = std::make_unique<LegacyImportJob>(request, RetroSystemTableService::Table());
    m_job = job.get();
    Log::Info() << "Import Legacy Project: reading " << request.batoceraFile.filename().string()
                << (request.scraperFile.empty() ? std::string() : " and " + request.scraperFile.filename().string());
    GDEProgressDialogOptions options;
    options.title = "Import Legacy Project";
    options.cancellable = true;
    options.size = {480.0f, 150.0f};
    m_progress = GDEProgressDialog::Run(m_editor.MainWindow(), m_editor.Application().Jobs(), std::move(job), options);
    m_progress->Closed.Connect(this, &RetroLegacyImportCommands::OnProgressClosed);
    return true;
}

void RetroLegacyImportCommands::OnProgressClosed(GDEDialogResult result)
{
    (void)result;
    m_progress = nullptr;
}

void RetroLegacyImportCommands::OnJobFinished(GDEJob* job, bool cancelled)
{
    if (job == nullptr || job != m_job)
        return;
    const LegacyImportJob* finished = m_job;
    m_job = nullptr;
    const LegacyImportRunner& runner = finished->Runner();
    if (cancelled || runner.GetState() == LegacyImportRunner::State::Cancelled)
    {
        Log::Info() << "Import Legacy Project: cancelled; nothing was written";
        m_editor.ShowStatusMessage("Import Legacy Project: cancelled");
        return;
    }
    if (runner.GetState() == LegacyImportRunner::State::Failed)
    {
        const std::string text = runner.Failure() ? runner.Failure()->ToString() : std::string("the import failed");
        Log::Error() << "Import Legacy Project: " << text;
        m_editor.ShowStatusMessage("Import Legacy Project failed: " + text);
        return;
    }
    // Done: the report first, then the new project.
    std::string text;
    for (const std::string& line : LegacyReportText::Format(runner.Report()))
        text += line + "\n";
    if (!text.empty())
        text.pop_back();
    RetroJobLog::WriteSummary(text);
    const std::filesystem::path projectFile = runner.ProjectFile();
    const std::string summary = LegacyReportText::Summary(runner.Report());
    if (m_editor.Documents().Open(projectFile))
        m_editor.ShowStatusMessage("Import Legacy Project: " + summary);
    else
        m_editor.ShowStatusMessage("Import Legacy Project: the project was written but could not be opened: " + projectFile.string());
}

} // namespace RetroManager
