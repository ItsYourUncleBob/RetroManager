#include "Views/Jobs/RetroJobController.h"

#include "Application/GDEEditorApplication.h"
#include "Application/GDEApplication.h"
#include "Application/GDEJobRunner.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "Log.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/Jobs/HashGamesJob.h"
#include "Views/Jobs/ImportJob.h"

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
    Adopt(m_editor.Application().Jobs().Start(
        std::make_unique<ImportJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(), std::move(command))));
    return true;
}

bool RetroJobController::StartHash(HashGamesRequest request, std::string command)
{
    GDDocument* document = nullptr;
    if (!CanStart(document))
        return false;
    Adopt(m_editor.Application().Jobs().Start(
        std::make_unique<HashGamesJob>(m_editor.Application(), *document, m_editor.Stack(), std::move(request), RetroSystemTableService::Table(), std::move(command))));
    return true;
}

void RetroJobController::Adopt(GDEJob* job)
{
    m_job = static_cast<RetroRunnerJob*>(job);
    BusyChanged.Emit();
}

void RetroJobController::OnJobFinished(GDEJob* job, bool cancelled)
{
    (void)cancelled;
    if (job == m_job && job != nullptr)
    {
        m_job = nullptr;
        BusyChanged.Emit();
    }
}

void RetroJobController::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    if (m_job == nullptr)
        return;
    // The job still lives in the runner until its next turn; its service is dropped now, while the document is still valid.
    RetroRunnerJob* job = m_job;
    m_job = nullptr;
    job->Abandon();
    BusyChanged.Emit();
}

} // namespace RetroManager
