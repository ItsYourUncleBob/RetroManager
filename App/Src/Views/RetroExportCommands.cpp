#include "Views/RetroExportCommands.h"

#include <chrono>
#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "Export/ExportDestinationCheck.h"
#include "Export/ExportPathRules.h"
#include "Export/ExportPlanReport.h"
#include "Export/ExportSnapshotBuilder.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "GDSetPropertyCommand.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Systems/RetroSystemTableService.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroDestinationPickerDialog.h"
#include "Views/RetroExportPlanDialog.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

RetroExportCommands::RetroExportCommands(GDEEditorApplication& editor, RetroServiceCommands& services) : m_editor(editor), m_services(services)
{
    // No default chords: the user binds the ones wanted in the keymap.
    Register(editor, ExportDataId, "Export Data",
             "Copy the ROMs, media, BIOS files and game lists of the project to a destination folder; what an earlier export wrote and the project no longer wants is removed (a plan is shown first)",
             &RetroExportCommands::ExportData, &RetroExportCommands::CanExportData);
    Register(editor, ExportNewDataId, "Export New Data",
             "The same as Export Data, trusting the destination's manifest: files that did not change in the sources are not looked at again",
             &RetroExportCommands::ExportNewData, &RetroExportCommands::CanExportNewData);
    Register(editor, ExportMetadataOnlyId, "Export Metadata Only", "Copy only the media and the game lists of the project to a destination folder; ROMs and BIOS files are not touched",
             &RetroExportCommands::ExportMetadataOnly, &RetroExportCommands::CanExportMetadataOnly);
    Register(editor, ExportGamelistsId, "Export Gamelists", "Write only the game lists (gamelist.xml) of the project to a destination folder, merged with the ones that are there",
             &RetroExportCommands::ExportGamelists, &RetroExportCommands::CanExportGamelists);
    m_services.Jobs().ExportPlanFinished.Connect(this, &RetroExportCommands::OnPlanFinished);
    m_services.Jobs().ExportRunFinished.Connect(this, &RetroExportCommands::OnRunFinished);

    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        for (const std::string_view id : {ExportDataId, ExportNewDataId, ExportMetadataOnlyId, ExportGamelistsId})
            tree->AddContextCommand(std::string(id), std::string(DestinationClassName));
    }
}

RetroExportCommands::~RetroExportCommands() = default;

void RetroExportCommands::Register(GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroExportCommands::*run)(),
                                   bool (RetroExportCommands::*can)() const)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(id), label, description);
    command->Bind(this, run, can);
}

void RetroExportCommands::BuildMenu(GDEMenuModel& model) const
{
    GDEMenuModel submenu;
    submenu.AddCommand(std::string(ExportDataId));
    submenu.AddCommand(std::string(ExportNewDataId));
    submenu.AddCommand(std::string(ExportMetadataOnlyId));
    submenu.AddCommand(std::string(ExportGamelistsId));
    model.AddSubmenu(std::string(MenuTitle), submenu);
}

std::vector<Destination*> RetroExportCommands::AllDestinations() const
{
    std::vector<Destination*> result;
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || document->Root() == nullptr)
        return result;
    for (const auto& container : document->Root()->Children())
    {
        if (dynamic_cast<Destinations*>(container.get()) == nullptr)
            continue;
        for (const auto& child : container->Children())
        {
            if (auto* destination = dynamic_cast<Destination*>(child.get()))
                result.push_back(destination);
        }
    }
    return result;
}

Destination* RetroExportCommands::SelectedDestination() const
{
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* destination = dynamic_cast<Destination*>(object))
            return destination;
    }
    return nullptr;
}

bool RetroExportCommands::CanRun(ExportMode mode) const
{
    (void)mode;
    return m_stage == Stage::Idle && m_services.IsIdle() && !AllDestinations().empty();
}

std::string RetroExportCommands::CommandText(const char* suffix) const
{
    std::string text = std::format("{} ({})", ExportRunResult::ModeName(m_mode), m_destinationName);
    if (suffix != nullptr)
        text += suffix;
    return text;
}

void RetroExportCommands::Run(ExportMode mode)
{
    if (!CanRun(mode))
        return;
    m_mode = mode;
    Destination* target = SelectedDestination();
    const std::vector<Destination*> all = AllDestinations();
    if (target == nullptr && all.size() == 1)
        target = all.front();
    if (target != nullptr)
    {
        m_destinationName = target->Name();
        Begin(target->Id());
        return;
    }
    std::vector<RetroDestinationRow> rows;
    for (const Destination* destination : all)
        rows.push_back({destination->Id(), destination->Name(), destination->RootPath()});
    m_stage = Stage::Picking;
    m_picker = m_editor.Application().AddWindow(std::make_unique<RetroDestinationPickerDialog>(m_editor.MainWindow(), ExportRunResult::ModeName(mode), std::move(rows)));
    m_pickerClosed = m_picker->Closed.Connect(this, &RetroExportCommands::OnPickerClosed);
    m_picker->Open();
}

void RetroExportCommands::OnPickerClosed(GDEDialogResult result)
{
    RetroDestinationPickerDialog* picker = m_picker;
    m_picker = nullptr;
    const UniqueId chosen = picker != nullptr ? picker->Selected() : UniqueId();
    if (result != GDEDialogResult::Ok || chosen.IsNull())
    {
        m_stage = Stage::Idle;
        return;
    }
    const auto* destination = dynamic_cast<const Destination*>(m_editor.Documents().Current() != nullptr ? m_editor.Documents().Current()->Find(chosen) : nullptr);
    m_destinationName = destination != nullptr ? destination->Name() : std::string();
    m_stage = Stage::Idle;
    Begin(chosen);
}

void RetroExportCommands::Fail(const std::string& text)
{
    Log::Error() << ExportRunResult::ModeName(m_mode) << ": " << text;
    m_stage = Stage::Message;
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), ExportRunResult::ModeName(m_mode), GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroExportCommands::OnMessageClosed);
    m_message->Open();
}

void RetroExportCommands::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
    m_stage = Stage::Idle;
}

void RetroExportCommands::Begin(const UniqueId& destination)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr || !RetroSystemTableService::HasTable())
        return;
    m_destination = destination;
    if (const std::optional<std::string> problem = ExportDestinationCheck::Problem(*document, destination))
    {
        Fail(*problem);
        return;
    }
    ExportRequest request;
    request.destination = destination;
    request.mode = m_mode;
    std::expected<ExportSnapshot, Error> snapshot = ExportSnapshotBuilder::Build(*document, request, RetroSystemTableService::Table());
    if (!snapshot)
    {
        Fail(snapshot.error().ToString());
        return;
    }
    m_stage = Stage::Planning;
    if (!m_services.Jobs().StartExportPlan(std::make_shared<const ExportSnapshot>(std::move(*snapshot)), CommandText(": plan")))
        m_stage = Stage::Idle;
}

void RetroExportCommands::OnPlanFinished(const std::shared_ptr<const ExportRunPlan>& plan, const std::string& error)
{
    if (m_stage != Stage::Planning)
        return;
    if (plan == nullptr)
    {
        m_stage = Stage::Idle;
        if (error != "cancelled")
            Fail(error);
        return;
    }
    m_plan = plan;
    RetroJobLog::WriteSummary(std::format("{} to '{}': plan: {}", ExportRunResult::ModeName(plan->mode), plan->destinationName, plan->SummaryText()));
    ExportPlanReport report = ExportPlanReport::Build(*plan, ExportPlanReport::FreeSpaceAt(plan->root), m_changeLimit);
    LogPlanDetails(*plan, report);
    m_stage = Stage::Reviewing;
    m_planDialog = m_editor.Application().AddWindow(std::make_unique<RetroExportPlanDialog>(m_editor.MainWindow(), plan, std::move(report)));
    m_planClosed = m_planDialog->Closed.Connect(this, &RetroExportCommands::OnPlanDialogClosed);
    m_planDialog->Open();
}

void RetroExportCommands::LogPlanDetails(const ExportRunPlan& plan, const ExportPlanReport& report) const
{
    std::string text;
    for (const ExportBiosCount& count : plan.biosCounts)
        text += (text.empty() ? "" : "\n") + count.Text();
    if (!report.hiddenRows.empty())
    {
        text += (text.empty() ? "" : "\n") + std::format("{} to '{}': the removals, replacements, files in the way and problems that the plan dialog does not list:", ExportRunResult::ModeName(plan.mode),
                                                         plan.destinationName);
        for (const std::string& line : report.HiddenRowLines())
            text += "\n" + line;
    }
    if (!text.empty())
        RetroJobLog::WriteSummary(text);
}

void RetroExportCommands::OnPlanDialogClosed(GDEDialogResult result)
{
    const bool nothingToDo = m_planDialog != nullptr && m_planDialog->Report().nothingToDo;
    m_planDialog = nullptr;
    if (result != GDEDialogResult::Ok)
    {
        m_stage = Stage::Idle;
        const std::string text = nothingToDo ? "nothing to do: the destination is up to date" : "cancelled; nothing was written";
        Log::Info() << ExportRunResult::ModeName(m_mode) << " (" << m_destinationName << "): " << text;
        m_editor.ShowStatusMessage(std::format("{} to '{}': {}", ExportRunResult::ModeName(m_mode), m_destinationName, text));
        m_plan.reset();
        return;
    }
    m_stage = Stage::Running;
    if (!m_services.Jobs().StartExportRun(m_plan, ExportOptions{}, CommandText()))
        m_stage = Stage::Idle;
}

void RetroExportCommands::OnRunFinished(const ExportRunResult& result)
{
    if (m_stage != Stage::Running)
        return;
    m_stage = Stage::Idle;
    m_plan.reset();
    m_lastResult = result;
    ++m_runCount;
    // A project that was closed meanwhile is not the one the export belongs to.
    if (m_editor.Documents().Current() == nullptr)
        return;
    Report(result);
    RecordLastExport(result);
}

void RetroExportCommands::Report(const ExportRunResult& result)
{
    std::string text = std::format("{} to '{}': {}", ExportRunResult::ModeName(result.mode), m_destinationName, result.SummaryText());
    std::size_t removals = 0;
    for (const ExportRemovedFile& removed : result.removedFiles)
    {
        if (++removals > MaxLoggedRemovals)
            break;
        std::string what = removed.system.empty() ? ExportPathRules::SystemOf(removed.path) : removed.system;
        if (!removed.game.empty())
            what += (what.empty() ? "" : ", ") + removed.game;
        text += "\n  removed: " + removed.path + (what.empty() ? std::string() : " (" + what + ")");
    }
    if (result.removedFiles.size() > MaxLoggedRemovals)
        text += std::format("\n  removed: ... and {} more", result.removedFiles.size() - MaxLoggedRemovals);
    std::size_t lines = 0;
    for (const ExportFailure& failure : result.failures)
    {
        if (++lines > MaxLoggedProblems)
            break;
        text += "\n  failed: " + failure.Text();
    }
    std::size_t problems = 0;
    for (const ExportProblem& problem : result.problems)
    {
        if (++lines > MaxLoggedProblems)
        {
            ++problems;
            continue;
        }
        text += "\n  problem: " + problem.Text();
    }
    if (problems != 0)
        text += std::format("\n  problem: ... and {} more", problems);
    if (!result.error.empty())
        text += "\n  failed: " + result.error;
    RetroJobLog::WriteSummary(text);
    m_editor.ShowStatusMessage(std::format("{} to '{}': {}", ExportRunResult::ModeName(result.mode), m_destinationName, result.SummaryText()));
}

void RetroExportCommands::RecordLastExport(const ExportRunResult& result)
{
    GDDocument* document = m_editor.Documents().Current();
    auto* destination = document != nullptr ? dynamic_cast<Destination*>(document->Find(m_destination)) : nullptr;
    if (destination == nullptr)
        return;
    const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*destination, "LastExport", Value::From(result.LastExportText(now)));
    if (!set)
    {
        Log::Warning() << "The last export of '" << m_destinationName << "' could not be recorded: " << set.error();
        return;
    }
    (*set)->SetText(std::format("{} ({})", ExportRunResult::ModeName(result.mode), m_destinationName));
    m_editor.Stack().Execute(std::move(*set));
}

} // namespace RetroManager
