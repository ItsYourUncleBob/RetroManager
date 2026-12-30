#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "Dialogs/GDEDialog.h"
#include "Import/Legacy/LegacyImportRequest.h"
#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
class GDEJob;
class GDEProgressDialog;
} // namespace GenericData

namespace RetroManager
{

class LegacyImportJob;
class RetroLegacyImportDialog;

// The command "Retro.ImportLegacyProject" ("Import Legacy Project..."), in the File menu beside New and Open. It opens RetroLegacyImportDialog; on
// Import a LegacyImportJob runs under the progress dialog (reading, converting, saving; Cancel leaves no project folder). When the job is done
// the new project is opened (it is saved, so it is clean), the report goes to the Output panel and a one-line summary to the status bar. A
// failure or a cancel is logged and the open project stays as it was. It needs no open project.
class RetroLegacyImportCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view ImportLegacyProjectId = "Retro.ImportLegacyProject";

    explicit RetroLegacyImportCommands(GenericData::GDEEditorApplication& editor);
    ~RetroLegacyImportCommands() override;
    RetroLegacyImportCommands(const RetroLegacyImportCommands&) = delete;
    RetroLegacyImportCommands& operator=(const RetroLegacyImportCommands&) = delete;

    // What the command does: the dialog. Nothing while the dialog or an import is open, or when the system table is not loaded (logged).
    void ImportLegacyProject();
    [[nodiscard]] bool CanImportLegacyProject() const;

    // Starts the import for `request` without the dialog (what Import in the dialog does).
    bool StartImport(const LegacyImportRequest& request);

    [[nodiscard]] RetroLegacyImportDialog* Dialog() const { return m_dialog; }
    [[nodiscard]] GenericData::GDEProgressDialog* Progress() const { return m_progress; }
    // True from the start of an import until its project is open (or it failed or was cancelled).
    [[nodiscard]] bool IsImporting() const { return m_job != nullptr; }

private:
    void OnDialogClosed(GenericData::GDEDialogResult result);
    void OnProgressClosed(GenericData::GDEDialogResult result);
    void OnJobFinished(GenericData::GDEJob* job, bool cancelled);

    GenericData::GDEEditorApplication& m_editor;
    RetroLegacyImportDialog* m_dialog = nullptr;
    GenericData::GDEProgressDialog* m_progress = nullptr;
    LegacyImportJob* m_job = nullptr; // owned by the job runner
    LegacyImportRequest m_request;
    GenericData::Connection m_finished;
};

} // namespace RetroManager
