#include "Views/Jobs/RetroJobController.h"

#include "Application/GDEEditorApplication.h"
#include "Application/GDEApplication.h"
#include "Application/GDEJobRunner.h"
#include "Application/GDEWindow.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "Log.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/Jobs/BulkJob.h"
#include "Views/Jobs/ExportPlanJob.h"
#include "Views/Jobs/ExportRunJob.h"
#include "Views/Jobs/HashGamesJob.h"
#include "Views/Jobs/IdentifyGamesJob.h"
#include "Views/Jobs/ImportJob.h"
#include "Views/Jobs/ListFilterJob.h"

namespace RetroManager
{

using namespace GenericData;

RetroJobController::RetroJobController(GDEEditorApplication& editor) : m_editor(editor)
{
    editor.Application().Jobs().JobFinished.Connect(this, &RetroJobController::OnJobFinished);
    editor.Documents().DocumentClosing.Connect(this, &RetroJobController::OnDocumentClosing);
}

RetroJobController::~RetroJobController()
{
    if (m_job != nullptr)
    {
        m_job->Abandon();
        m_job = nullptr;
    }
}

bool RetroJobController::CanStart(GDDocument*& document) const
{
    document = m_editor.Documents().Current();
    if (m_job != nullptr)
    {
        Log::Warning() << "Another import or hash job is still running";
        return false;
    }
    if (document == nullptr)
    {
        Log::Warning() << "No project is open";
        return false;
    }
    if (!RetroSystemTableService::HasTable())
    {
        Log::Error() << "The system table is not loaded, so nothing can be imported or hashed";
        return false;
    }
    return true;
}

bool RetroJobController::StartImport(ImportRequest request, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<ImportJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(),
                                      std::move(command)));
    return true;
}

bool RetroJobController::StartHash(HashGamesRequest request, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<HashGamesJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(),
                                         std::move(command)));
    return true;
}

bool RetroJobController::StartIdentify(IdentifyRequest request, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<IdentifyGamesJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(),
                                             std::move(command)));
    return true;
}

bool RetroJobController::StartListFilter(ListFilterRequest request, std::string command, bool useLaunchBox)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    auto job = std::make_unique<ListFilterJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(),
                                               std::move(command));
    job->SetUseLaunchBox(useLaunchBox);
    Adopt(std::move(job));
    return true;
}

bool RetroJobController::StartBulk(BulkPlan plan, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<BulkJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(plan), std::move(command)));
    return true;
}

bool RetroJobController::StartExportPlan(std::shared_ptr<const ExportSnapshot> snapshot, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<ExportPlanJob>(m_editor.Application(), std::move(snapshot), std::move(command)));
    return true;
}

bool RetroJobController::StartExportRun(std::shared_ptr<const ExportRunPlan> plan, ExportOptions options, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(std::make_unique<ExportRunJob>(m_editor.Application(), std::move(plan), options, std::move(command)));
    return true;
}

bool RetroJobController::StartJob(std::unique_ptr<RetroRunnerJob> job, float dialogWidth)
{
    GDDocument* document = nullptr;
    if (!CanStart(document) || job == nullptr)
        return false;
    Adopt(std::move(job), dialogWidth);
    m_jobIsGeneric = true;
    return true;
}

void RetroJobController::Adopt(std::unique_ptr<RetroRunnerJob> job, float dialogWidth)
{
    m_job = job.get();
    m_jobIsGeneric = false;
    GDEProgressDialogOptions options;
    options.title = job->Command();
    options.cancellable = true;
    options.size = {dialogWidth, options.size.height};
    m_dialog = GDEProgressDialog::Run(m_editor.MainWindow(), m_editor.Application().Jobs(), std::move(job), options);
    m_dialog->Closed.Connect(this, &RetroJobController::OnDialogClosed);
    BusyChanged.Emit();
}

void RetroJobController::OnDialogClosed(GDEDialogResult result)
{
    (void)result;
    m_dialog = nullptr;
}

void RetroJobController::OnJobFinished(GDEJob* job, bool cancelled)
{
    if (job == m_job && job != nullptr)
    {
        RetroRunnerJob* const ended = m_job;
        const bool generic = m_jobIsGeneric;
        m_job = nullptr;
        m_jobIsGeneric = false;
        BusyChanged.Emit();
        if (generic)
            JobEnded.Emit(*ended, cancelled);
        if (!cancelled)
        {
            if (const auto* filter = dynamic_cast<const ListFilterJob*>(job))
                ListFilterFinished.Emit(filter->Result());
            else if (const auto* bulk = dynamic_cast<const BulkJob*>(job))
                BulkFinished.Emit(bulk->Result());
        }
        // The export jobs report in every case, so that the command that started them can end its flow.
        if (const auto* plan = dynamic_cast<const ExportPlanJob*>(job))
        {
            static const std::shared_ptr<const ExportRunPlan> none;
            ExportPlanFinished.Emit(cancelled ? none : plan->Plan(), cancelled ? std::string("cancelled") : plan->Error());
        }
        else if (const auto* run = dynamic_cast<const ExportRunJob*>(job))
        {
            if (run->HasResult())
            {
                ExportRunFinished.Emit(run->Result());
            }
            else
            {
                ExportRunResult unfinished;
                unfinished.mode = run->Plan().mode;
                unfinished.cancelled = true;
                ExportRunFinished.Emit(unfinished);
            }
        }
    }
}

void RetroJobController::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    if (m_job == nullptr)
        return;
    // The job still lives in the runner until its next turn; its service is dropped now, while the document is still valid.
    RetroRunnerJob* job = m_job;
    const bool generic = m_jobIsGeneric;
    m_job = nullptr;
    m_jobIsGeneric = false;
    job->Abandon();
    BusyChanged.Emit();
    if (generic)
        JobAbandoned.Emit(*job);
}

} // namespace RetroManager
