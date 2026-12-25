#include "Views/RetroBulkCommands.h"

#include <algorithm>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Curation/BulkCommandNames.h"
#include "Curation/BulkPlanner.h"
#include "Curation/BulkService.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDItem.h"
#include "GDSelection.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroOptions.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The systems below a selected container (Systems, Games): a walk that stops at the systems, so it never visits a game.
void AddSystemsBelow(const GDItem& item, std::vector<UniqueId>& systems)
{
    for (const auto& child : item.Children())
    {
        if (dynamic_cast<const RetroSystem*>(child.get()) != nullptr)
            systems.push_back(child->Id());
        else if (dynamic_cast<const RetroGame*>(child.get()) == nullptr)
            AddSystemsBelow(*child, systems);
    }
}

} // namespace

RetroBulkCommands::RetroBulkCommands(GDEEditorApplication& editor, RetroServiceCommands& services) : m_editor(editor), m_services(services)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    Register(commands, BulkCommandKind::IncludeAll, &RetroBulkCommands::IncludeAll, &RetroBulkCommands::CanIncludeAll);
    Register(commands, BulkCommandKind::ExcludeAll, &RetroBulkCommands::ExcludeAll, &RetroBulkCommands::CanExcludeAll);
    Register(commands, BulkCommandKind::ExcludeLowRated, &RetroBulkCommands::ExcludeLowRated, &RetroBulkCommands::CanExcludeLowRated);
    Register(commands, BulkCommandKind::OrderAlphabetically, &RetroBulkCommands::OrderAlphabetically, &RetroBulkCommands::CanOrderAlphabetically);
    Register(commands, BulkCommandKind::OrderByRanking, &RetroBulkCommands::OrderByRanking, &RetroBulkCommands::CanOrderByRanking);
    Register(commands, BulkCommandKind::ClearFavorites, &RetroBulkCommands::ClearFavorites, &RetroBulkCommands::CanClearFavorites);
    Register(commands, BulkCommandKind::CopyFavorites, &RetroBulkCommands::CopyFavorites, &RetroBulkCommands::CanCopyFavorites);
    Register(commands, BulkCommandKind::ClearKidGames, &RetroBulkCommands::ClearKidGames, &RetroBulkCommands::CanClearKidGames);
    Register(commands, BulkCommandKind::CopyKidGames, &RetroBulkCommands::CopyKidGames, &RetroBulkCommands::CanCopyKidGames);
    m_services.Jobs().BulkFinished.Connect(this, &RetroBulkCommands::OnBulkFinished);

    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        for (BulkCommandKind kind : {BulkCommandKind::IncludeAll, BulkCommandKind::ExcludeAll, BulkCommandKind::ExcludeLowRated, BulkCommandKind::OrderAlphabetically,
                                     BulkCommandKind::OrderByRanking})
            tree->AddContextCommand(std::string(BulkCommandNames::Id(kind)), std::string(RetroServiceCommands::SystemClassName));
    }
}

RetroBulkCommands::~RetroBulkCommands() = default;

void RetroBulkCommands::Register(GDECommandRegistry& commands, BulkCommandKind kind, void (RetroBulkCommands::*run)(), bool (RetroBulkCommands::*can)() const)
{
    GDECommand* command = RetroCommandRegistration::Obtain(commands, std::string(BulkCommandNames::Id(kind)), std::string(BulkCommandNames::Label(kind)),
                                                           std::string(BulkCommandNames::Description(kind)));
    command->Bind(this, run, can);
}

void RetroBulkCommands::BuildMenu(GDEMenuModel& model) const
{
    GDEMenuModel submenu;
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::IncludeAll)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::ExcludeAll)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::ExcludeLowRated)));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::OrderAlphabetically)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::OrderByRanking)));
    submenu.AddSeparator();
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::ClearFavorites)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::CopyFavorites)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::ClearKidGames)));
    submenu.AddCommand(std::string(BulkCommandNames::Id(BulkCommandKind::CopyKidGames)));
    model.AddSubmenu(std::string(MenuTitle), submenu);
}

BulkRequest RetroBulkCommands::RequestFor(BulkCommandKind kind) const
{
    BulkRequest request;
    request.kind = kind;
    request.options = RetroOptions::BulkOptionsOf(m_editor);
    const bool ordering = BulkCommandNames::IsOrdering(kind);
    for (GDObject* object : m_editor.Selection().Objects())
    {
        if (auto* game = dynamic_cast<RetroGame*>(object))
        {
            if (!ordering)
                request.games.push_back(game->Id());
            else if (const auto* system = dynamic_cast<const RetroSystem*>(game->Owner()))
                request.systems.push_back(system->Id());
        }
        else if (auto* system = dynamic_cast<RetroSystem*>(object))
            request.systems.push_back(system->Id());
        else if (auto* item = dynamic_cast<GDItem*>(object))
            AddSystemsBelow(*item, request.systems);
    }
    return request;
}

bool RetroBulkCommands::CanRun(BulkCommandKind kind) const
{
    if (!m_services.IsIdle())
        return false;
    const BulkRequest request = RequestFor(kind);
    return !request.systems.empty() || !request.games.empty();
}

void RetroBulkCommands::Run(BulkCommandKind kind)
{
    if (!CanRun(kind))
        return;
    GDDocument* document = m_editor.Documents().Current();
    BulkPlan plan = BulkPlanner::Plan(*document, RequestFor(kind));
    if (plan.Work() > m_synchronousLimit)
    {
        m_services.Jobs().StartBulk(std::move(plan), std::string(BulkCommandNames::Label(kind)));
        return;
    }
    OnBulkFinished(BulkService::Apply(*document, m_editor.Stack(), std::move(plan)));
}

void RetroBulkCommands::OnBulkFinished(const BulkResult& result)
{
    m_last = result;
    Report(result);
}

void RetroBulkCommands::Report(const BulkResult& result)
{
    const std::size_t shown = std::min(result.lines.size(), MaxLogLines);
    for (std::size_t i = 0; i < shown; ++i)
        Log::Info() << result.lines[i];
    if (result.lines.size() > shown)
        Log::Info() << "... and " << (result.lines.size() - shown) << " more systems";
    for (const std::string& note : result.notes)
        Log::Warning() << std::string(BulkCommandNames::Label(result.kind)) << ": skipped: " << note;
    const std::string total = result.TotalText();
    Log::Info() << total;
    m_editor.ShowStatusMessage(total);
}

} // namespace RetroManager
