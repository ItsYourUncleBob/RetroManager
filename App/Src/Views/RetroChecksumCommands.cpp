#include "Views/RetroChecksumCommands.h"

#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroFilesSource.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Hashing/SourceChecksumLook.h"
#include "Import/ImportSnapshotBuilder.h"
#include "Log.h"
#include "Systems/RetroSystemTableService.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/ChecksumLookJob.h"
#include "Views/Jobs/ChecksumWriteJob.h"
#include "Views/RetroChecksumPreviewDialog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr const char* Title = "Write Missing Checksums to Source";

} // namespace

RetroChecksumCommands::RetroChecksumCommands(GDEEditorApplication& editor, RetroServiceCommands& services) : m_editor(editor), m_services(services)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(WriteChecksumsId), "Write Missing Checksums to Source...",
                                                           "Fill the empty crc32 and md5 values in the game lists of the selected source; shows what it would do first and keeps a backup");
    command->Bind(this, &RetroChecksumCommands::WriteChecksums, &RetroChecksumCommands::CanWriteChecksums);
    if (GDEProjectTree* tree = editor.ProjectTree())
        tree->AddContextCommand(std::string(WriteChecksumsId), std::string(SourceClassName));
    m_services.Jobs().JobEnded.Connect(this, &RetroChecksumCommands::OnJobEnded);
}

RetroChecksumCommands::~RetroChecksumCommands() = default;

RetroFilesSource* RetroChecksumCommands::SelectedSource() const
{
    const auto& objects = m_editor.Selection().Objects();
    return objects.size() == 1 ? dynamic_cast<RetroFilesSource*>(objects.front()) : nullptr;
}

bool RetroChecksumCommands::CanWriteChecksums() const
{
    return m_services.IsIdle() && m_preview == nullptr && m_message == nullptr && SelectedSource() != nullptr;
}

void RetroChecksumCommands::WriteChecksums()
{
    if (!CanWriteChecksums())
        return;
    const RetroFilesSource* selected = SelectedSource();
    for (ImportSourceInfo& source : ImportSnapshotBuilder::SourcesOf(*m_editor.Documents().Current()))
    {
        if (source.id != selected->Id())
            continue;
        // Refused before anything is touched.
        const std::string refusal = SourceChecksumLook::Refusal(source);
        if (!refusal.empty())
        {
            Log::Warning() << Title << ": " << refusal;
            ShowMessage(refusal);
            return;
        }
        const std::string command = std::format("Write Missing Checksums ({})", source.name);
        m_services.Jobs().StartJob(std::make_unique<ChecksumLookJob>(m_editor.Application(), std::move(source),
                                                                     SourceChecksumLook::ArcadeSystems(RetroSystemTableService::Table()), command));
        return;
    }
    Log::Warning() << Title << ": the source is not one of the project's Games Config";
}

void RetroChecksumCommands::OnJobEnded(RetroRunnerJob& job, bool cancelled)
{
    if (const auto* look = dynamic_cast<const ChecksumLookJob*>(&job); look != nullptr && !cancelled && look->Plan() != nullptr)
        ShowPlan(look->Plan());
}

void RetroChecksumCommands::ShowPlan(const std::shared_ptr<const ChecksumPlan>& plan)
{
    if (plan->cancelled)
        return;
    for (const ImportProblem& problem : plan->problems)
        Log::Warning() << Title << ": " << problem.Text();
    if (!plan->error.empty())
    {
        ShowMessage(plan->error);
        return;
    }
    if (plan->notWritable)
    {
        ShowMessage(std::format("The source '{}' cannot be written. Nothing was changed.", plan->source.name));
        return;
    }
    if (plan->ListsToWrite() == 0)
    {
        std::string text = std::format("Nothing to fill in the game lists of '{}'.", plan->source.name);
        for (const auto& [reason, count] : plan->LeftOut())
            text += std::format("\nLeft out: {} {}", count, reason);
        if (!plan->problems.empty())
            text += std::format("\n{} problem(s), see the log.", plan->problems.size());
        ShowMessage(text);
        return;
    }
    m_preview = m_editor.Application().AddWindow(std::make_unique<RetroChecksumPreviewDialog>(m_editor.MainWindow(), plan));
    m_previewClosed = m_preview->Closed.Connect(this, &RetroChecksumCommands::OnPreviewClosed);
    m_preview->Open();
}

void RetroChecksumCommands::OnPreviewClosed(GDEDialogResult result)
{
    const RetroChecksumPreviewDialog* preview = m_preview;
    m_preview = nullptr;
    const GDDocument* document = m_editor.Documents().Current();
    if (result != GDEDialogResult::Ok || preview == nullptr || document == nullptr)
        return;
    // The source as it is now: it may have been marked or removed while the preview was open.
    for (const ImportSourceInfo& source : ImportSnapshotBuilder::SourcesOf(*document))
    {
        const std::shared_ptr<const ChecksumPlan>& plan = preview->Plan();
        if (source.id != plan->source.id || source.location != plan->source.location || !SourceChecksumLook::Refusal(source).empty())
            continue;
        m_services.Jobs().StartJob(std::make_unique<ChecksumWriteJob>(m_editor.Application(), plan, preview->SelectedSystems(), document->Path().parent_path(),
                                                                      std::format("Write Missing Checksums ({})", source.name)));
        return;
    }
    Log::Warning() << Title << ": the source changed; nothing was written";
}

void RetroChecksumCommands::ShowMessage(const std::string& text)
{
    m_messageText = text;
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), Title, GDEMessageIcon::Info, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroChecksumCommands::OnMessageClosed);
    m_message->Open();
}

void RetroChecksumCommands::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

} // namespace RetroManager
