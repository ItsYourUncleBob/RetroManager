#pragma once

#include <memory>
#include <string>

#include "Application/GDEJob.h"
#include "Curation/BulkPlan.h"
#include "Curation/BulkResult.h"
#include "Curation/ListFilterTypes.h"
#include "Dialogs/GDEDialog.h"
#include "Export/ExportOptions.h"
#include "Export/ExportRunPlan.h"
#include "Export/ExportRequest.h"
#include "Export/ExportRunResult.h"
#include "Hashing/HashGamesTypes.h"
#include "Identify/IdentifyTypes.h"
#include "Import/ImportRequest.h"
#include "Signals.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEProgressDialog;
} // namespace GenericData

namespace RetroManager
{

class ExportPlanJob;
class RetroRunnerJob;

// Starts the import and hash commands as jobs under a modal progress dialog (GDEProgressDialog: the command as its title, the phase as its
// status, a Cancel button) and keeps the rule that only one of them runs at a time (they all change the project in one transaction at
// their end, and the command stack is held while that happens). The dialog blocks all input to the main window, so the project cannot be
// edited, undone, saved or closed while a job runs, and the commands are disabled (IsBusy) anyway.
//
// When the current document is about to close (or be replaced) the running job is cancelled and its service dropped at once, so nothing
// holds the document or the command stack afterwards. With the dialog open this can only be done in code (the menus, the shortcuts and the
// window's close button are blocked), but the safety stays: the document manager's API can still be called by code.
class RetroJobController : public GenericData::SignalReceiver
{
public:
    explicit RetroJobController(GenericData::GDEEditorApplication& editor);
    ~RetroJobController() override;
    RetroJobController(const RetroJobController&) = delete;
    RetroJobController& operator=(const RetroJobController&) = delete;

    // True while an import or hash job runs.
    bool IsBusy() const { return m_job != nullptr; }
    // The running job, or null.
    RetroRunnerJob* Job() const { return m_job; }
    // The progress dialog of the running job, or null.
    GenericData::GDEProgressDialog* Dialog() const { return m_dialog; }

    // Starts the command on the current document; false (with a logged reason) when a job runs, no project is open or the system table is
    // missing. `command` is the label of the job ("Import Data").
    bool StartImport(ImportRequest request, std::string command);
    bool StartHash(HashGamesRequest request, std::string command);
    bool StartIdentify(IdentifyRequest request, std::string command);
    // `useLaunchBox` false: match by title only (tests).
    bool StartListFilter(ListFilterRequest request, std::string command, bool useLaunchBox = true);

    // Applies a bulk curation plan under the progress dialog.
    bool StartBulk(BulkPlan plan, std::string command);

    // Makes the plan of an export under the progress dialog (writes nothing): the job reads the project into a snapshot first (on the main
    // thread, after the dialog has been painted with "Reading the project..."), then the sources and the destination. A project that cannot be
    // exported ends the job without a plan, with the reason in ExportPlanFinished.
    bool StartExportPlan(ExportRequest request, std::string command);
    // Runs a plan under the progress dialog.
    bool StartExportRun(std::shared_ptr<const ExportRunPlan> plan, ExportOptions options, std::string command);

    // Runs any other job (the scraping jobs) under the progress dialog, `dialogWidth` logical units wide; the same checks as the others. The
    // command that started it learns of its end through JobEnded (or JobAbandoned).
    bool StartJob(std::unique_ptr<RetroRunnerJob> job, float dialogWidth = 420.0f);

    // The state of IsBusy changed.
    GenericData::Signal<> BusyChanged;
    // A Filter By List File job ended without being cancelled (also when it failed: the result says so), after its progress dialog closed.
    GenericData::Signal<const ListFilterResult&> ListFilterFinished;

    // A bulk command's job ended without being cancelled, after its progress dialog closed.
    GenericData::Signal<const BulkResult&> BulkFinished;

    // An export plan job ended: the plan (null when there is none, with the reason in the second argument, "cancelled" after Cancel).
    GenericData::Signal<const std::shared_ptr<const ExportRunPlan>&, const std::string&> ExportPlanFinished;
    // An export job ended (also a cancelled or failed export: the result says so; a job that was cancelled before it ran gives a result that
    // says cancelled and nothing else).
    GenericData::Signal<const ExportRunResult&> ExportRunFinished;

    // A job that StartJob started has ended (the second argument: it was cancelled, which a job that finishes its own way after Cancel does
    // not report). Emitted after BusyChanged and after the progress dialog was told, so the slot may start the next step.
    GenericData::Signal<RetroRunnerJob&, bool> JobEnded;
    // The document is closing: the job was dropped at once and will not report JobEnded.
    GenericData::Signal<RetroRunnerJob&> JobAbandoned;

private:
    bool CanStart(GenericData::GDDocument*& document) const;
    // Starts the job under the progress dialog.
    void Adopt(std::unique_ptr<RetroRunnerJob> job, float dialogWidth = 420.0f);
    void OnJobFinished(GenericData::GDEJob* job, bool cancelled);
    void OnDialogClosed(GenericData::GDEDialogResult result);
    void OnDocumentClosing(GenericData::GDDocument& document);

    GenericData::GDEEditorApplication& m_editor;
    RetroRunnerJob* m_job = nullptr;
    // Jobs of StartJob (the others are known by their type).
    bool m_jobIsGeneric = false;
    GenericData::GDEProgressDialog* m_dialog = nullptr;
};

} // namespace RetroManager
