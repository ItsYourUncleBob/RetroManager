#include "Views/RetroMixCommands.h"

#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Imaging/MarqueeMixTemplate.h"
#include "Imaging/MixGenerator.h"
#include "Imaging/MixPlanBuilder.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Systems/RetroSystemTableService.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/MixGenerateJob.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroScrapeCommands.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

} // namespace

RetroMixCommands::RetroMixCommands(GDEEditorApplication& editor, RetroServiceCommands& services, RetroScrapeCommands& scrape)
    : m_editor(editor), m_services(services), m_scrape(scrape)
{
    Register(editor, RegenerateStaleId, "Regenerate Stale Mix Images",
             "Make the pictures of the mix outputs again whose picture is missing or was made from something that has changed (a layout, a layer, a source image), for the "
             "selected games or systems, or the whole project; pictures of games that no layout can be made for any more are removed. Writes under the project's Generated folder only",
             &RetroMixCommands::RegenerateStale, &RetroMixCommands::CanRegenerate);
    Register(editor, RegenerateAllId, "Regenerate All Mix Images",
             "Make every picture of every mix output again, for the selected games or systems, or the whole project. Writes under the project's Generated folder only",
             &RetroMixCommands::RegenerateAll, &RetroMixCommands::CanRegenerate);
    Register(editor, AddMarqueeMixId, "Add Marquee Mix",
             "Add a marquee mix to the project as a starting point: the Pixelcade marquee, or the game's logo over its fan art, or over a colour, as a 1920 x 360 picture "
             "published as the output \"marquee\"; one undo step",
             &RetroMixCommands::AddMarqueeMix, &RetroMixCommands::CanAddMarqueeMix);
    m_services.Jobs().JobEnded.Connect(this, &RetroMixCommands::OnJobEnded);
    m_services.Jobs().JobAbandoned.Connect(this, &RetroMixCommands::OnJobAbandoned);
    if (GDEProjectTree* tree = editor.ProjectTree())
        tree->AddContextCommand(std::string(AddMarqueeMixId), std::string(MixesClassName));
}

RetroMixCommands::~RetroMixCommands() = default;

void RetroMixCommands::Register(GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroMixCommands::*run)(),
                                bool (RetroMixCommands::*can)() const)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(id), label, description);
    command->Bind(this, run, can);
}

void RetroMixCommands::BuildMenu(GDEMenuModel& model) const
{
    GDEMenuModel submenu;
    submenu.AddCommand(std::string(RegenerateStaleId));
    submenu.AddCommand(std::string(RegenerateAllId));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(AddMarqueeMixId));
    model.AddSubmenu(std::string(MenuTitle), submenu);
}

bool RetroMixCommands::CanRegenerate() const
{
    const GDDocument* document = m_editor.Documents().Current();
    return document != nullptr && RetroSystemTableService::HasTable() && m_job == nullptr && m_message == nullptr && !m_scrape.IsBusy() && m_services.IsIdle();
}

bool RetroMixCommands::CanAddMarqueeMix() const
{
    return m_editor.Documents().Current() != nullptr && m_job == nullptr && m_message == nullptr && !m_scrape.IsBusy() && m_services.IsIdle();
}

MixGenerateScope RetroMixCommands::ScopeOfSelection(std::string& what) const
{
    std::vector<UniqueId> games;
    std::vector<UniqueId> systems;
    std::string gameName;
    std::string systemName;
    for (const GDObject* object : m_editor.Selection().Objects())
    {
        if (const auto* game = dynamic_cast<const RetroGame*>(object))
        {
            games.push_back(game->Id());
            gameName = std::string(game->Name());
        }
        else if (const auto* system = dynamic_cast<const RetroSystem*>(object))
        {
            systems.push_back(system->Id());
            systemName = SystemIdOf(*system);
        }
    }
    if (!games.empty())
    {
        what = games.size() == 1 ? gameName : std::format("{} games", games.size());
        return MixGenerateScope::Games(std::move(games));
    }
    if (!systems.empty())
    {
        what = systems.size() == 1 ? systemName : std::format("{} systems", systems.size());
        return MixGenerateScope::Systems(std::move(systems));
    }
    what = "project";
    return MixGenerateScope::Project();
}

void RetroMixCommands::RegenerateStale()
{
    if (!CanRegenerate())
        return;
    std::string what;
    MixGenerateScope scope = ScopeOfSelection(what);
    Begin(std::move(scope), MixGenerateMode::Stale, std::format("Regenerate Stale Mix Images ({})", what), UniqueId());
}

void RetroMixCommands::RegenerateAll()
{
    if (!CanRegenerate())
        return;
    std::string what;
    MixGenerateScope scope = ScopeOfSelection(what);
    Begin(std::move(scope), MixGenerateMode::All, std::format("Regenerate All Mix Images ({})", what), UniqueId());
}

bool RetroMixCommands::RegenerateOutput(const UniqueId& gameId, const UniqueId& mixConfigId)
{
    if (!CanRegenerate() || gameId.IsNull() || mixConfigId.IsNull())
        return false;
    const GDDocument* document = m_editor.Documents().Current();
    const auto* game = dynamic_cast<const RetroGame*>(document->Find(gameId));
    if (game == nullptr)
        return false;
    Begin(MixGenerateScope::Games({gameId}), MixGenerateMode::All, std::format("Regenerate Mix Image ({})", std::string(game->Name())), mixConfigId);
    return true;
}

void RetroMixCommands::Begin(MixGenerateScope scope, MixGenerateMode mode, std::string command, const UniqueId& onlyConfig)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
        return;
    MixPlanBuilder builder(*document);
    auto snapshot = MixGenerator::BuildSnapshot(builder, scope, mode);
    if (!snapshot)
    {
        Fail(command, snapshot.error().ToString() + ". Save the project first.");
        return;
    }
    if (!onlyConfig.IsNull())
        std::erase_if(snapshot->items, [&onlyConfig](const MixGenerateItem& item) { return item.output.mixConfigId != onlyConfig; });
    if (snapshot->items.empty())
    {
        const std::string text = command + ": nothing to do: no scraped game of this scope has a mix output (a mix configuration with an output tag)";
        Report(text, text);
        ++m_runCount;
        return;
    }
    if (!m_scrape.BeginExternalRun())
        return;
    auto shared = std::make_shared<const MixGenerateSnapshot>(std::move(*snapshot));
    auto job = std::make_unique<MixGenerateJob>(m_editor.Application(), shared, command);
    MixGenerateJob* raw = job.get();
    m_command = command;
    m_document = document;
    m_job = raw;
    if (!m_services.Jobs().StartJob(std::move(job), ProgressDialogWidth))
    {
        m_job = nullptr;
        m_document = nullptr;
        m_scrape.EndExternalRun();
    }
}

void RetroMixCommands::OnJobAbandoned(RetroRunnerJob& job)
{
    if (&job != m_job)
        return;
    m_job = nullptr;
    m_document = nullptr;
    m_scrape.EndExternalRun();
}

void RetroMixCommands::OnJobEnded(RetroRunnerJob& job, bool cancelled)
{
    if (&job != m_job)
        return;
    auto& run = static_cast<MixGenerateJob&>(job);
    m_job = nullptr;
    GDDocument* started = m_document;
    m_document = nullptr;
    if (m_editor.Documents().Current() == nullptr || m_editor.Documents().Current() != started)
        Log::Warning() << m_command << ": the project was closed before the run ended; the pictures made stay in its Generated folder";
    else if (!run.HasReport())
    {
        if (cancelled)
            Report(m_command + ": cancelled before it ran; nothing was changed", m_command + ": cancelled");
        else
            Fail(m_command, run.Error());
    }
    else
    {
        m_lastReport = run.Report();
        const std::string status = m_lastReport.StatusLine();
        Report(m_command + ": " + status + "\n" + m_lastReport.Text(), status);
    }
    ++m_runCount;
    // What the views read from disk (the Media tab's mix cells) is out of date now.
    m_scrape.EndExternalRun();
}

void RetroMixCommands::AddMarqueeMix()
{
    if (!CanAddMarqueeMix())
        return;
    GDDocument* document = m_editor.Documents().Current();
    const std::string command = "Add Marquee Mix";
    auto added = MarqueeMixTemplate::Add(*document, m_editor.Stack());
    if (!added)
    {
        Fail(command, added.error().ToString());
        return;
    }
    std::string text = command + ": added the mix \"" + added->mixName + "\" (1920 x 360: the Pixelcade marquee, else the logo over fan art, else the logo over a colour) with its three sources";
    if (added->configAdded)
        text += " and the mix configuration \"" + added->configName + "\" (output tag \"" + std::string(MarqueeMixTemplate::OutputTag) + "\") in " + added->gameConfigName;
    for (const std::string& note : added->notes)
        text += "\n  note: " + note;
    Report(text, text.substr(0, text.find('\n')));
    ++m_runCount;
    // The new mix is shown in the Mix tab.
    if (GDObject* mix = document->Find(added->mixId))
        m_editor.Selection().Set({mix});
}

void RetroMixCommands::Fail(const std::string& command, const std::string& text)
{
    Log::Error() << command << ": " << text;
    m_lastLog = command + ": " + text;
    m_lastStatus = m_lastLog;
    m_editor.ShowStatusMessage(m_lastStatus);
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), command, GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroMixCommands::OnMessageClosed);
    m_message->Open();
}

void RetroMixCommands::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

void RetroMixCommands::Report(const std::string& text, const std::string& status)
{
    RetroJobLog::WriteSummary(text);
    m_lastLog = text;
    m_lastStatus = status;
    m_editor.ShowStatusMessage(status);
}

} // namespace RetroManager
