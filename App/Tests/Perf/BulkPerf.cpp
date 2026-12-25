#include "Perf/BulkPerf.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

#include "Curation/BulkApplier.h"
#include "Curation/BulkCommandNames.h"
#include "Curation/BulkPlanner.h"
#include "Curation/BulkRequest.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroIncludedGamesCache.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Games/RetroTreeColumns.h"
#include "GDCommandStack.h"
#include "GDMoveCommand.h"
#include "GDTransaction.h"
#include "GDDocument.h"
#include "GDRegistry.h"
#include "Perf/PerfProcess.h"
#include "Perf/PerfTimer.h"
#include "Support/TestFolder.h"
#include "Support/TestNewProject.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManagerPerf
{

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr double Megabyte = 1024.0 * 1024.0;

template <class T>
T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    return nullptr;
}

std::string TitleOf(std::uint64_t id)
{
    static const char* const First[] = {"Super", "Mega", "Turbo", "Royal", "Crystal", "Shadow", "Neon", "Iron", "Golden", "Silent"};
    static const char* const Second[] = {"Dragon", "Racer", "Knight", "Quest", "Fighter", "Island", "Pilot", "Garden", "Tower", "Voyage"};
    static const char* const Third[] = {"World", "Legends", "Arena", "Chronicles", "Tactics", "Rally", "Saga", "Heroes"};
    return std::format("{} {} {} {}", First[(id * 7) % 10], Second[(id / 10) % 10], Third[(id / 100) % 8], id);
}

// Runs one command: plan, sliced apply (longest slice), undo, redo, repeat plan. The sliced apply is the one that stays.
void Measure(GDDocument& document, GDCommandStack& stack, const std::vector<UniqueId>& systems, BulkCommandKind kind, const char* scope)
{
    BulkRequest request;
    request.kind = kind;
    request.systems = systems;
    PerfTimer planTimer;
    BulkPlan plan = BulkPlanner::Plan(document, request);
    const double planSeconds = planTimer.Seconds();
    const std::size_t work = plan.Work();
    const std::size_t changes = plan.changes.size();
    const std::size_t reorders = plan.reorders.size();

    double applySeconds = 0.0;
    double longestSlice = 0.0;
    std::size_t slices = 0;
    {
        PerfTimer applyTimer;
        BulkApplier applier(document, stack, std::move(plan));
        while (!applier.IsDone())
        {
            PerfTimer slice;
            applier.ApplySlice(std::chrono::milliseconds(100));
            longestSlice = std::max(longestSlice, slice.Seconds());
            ++slices;
        }
        PerfTimer commit;
        applier.Commit();
        longestSlice = std::max(longestSlice, commit.Seconds());
        applySeconds = applyTimer.Seconds();
    }
    PerfTimer undo;
    stack.Undo();
    const double undoSeconds = undo.Seconds();
    PerfTimer redo;
    stack.Redo();
    const double redoSeconds = redo.Seconds();
    const BulkPlan repeat = BulkPlanner::Plan(document, request);
    std::printf("%-22s %-14s plan %6.3f s  apply %6.3f s (%zu steps, %zu slices, longest %6.3f s)  undo %6.3f s  redo %6.3f s  repeat plans %zu  [%zu changes, %zu reorders]  peak %4.0f MB\n",
                std::string(BulkCommandNames::Label(kind)).c_str(), scope, planSeconds, applySeconds, work, slices, longestSlice, undoSeconds, redoSeconds,
                repeat.changes.size() + repeat.reorders.size(), changes, reorders, static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
}

} // namespace

int BulkPhase(int games, int systems)
{
    const std::filesystem::path assets(RETRO_ASSETS_DIR);
    const std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    if (!table)
    {
        std::fprintf(stderr, "the system table did not load: %s\n", table.error().ToString().c_str());
        return 1;
    }
    TestFolder folder("BulkPerf");
    PerfTimer generate;
    GDDocument document("BulkPerf");
    document.SetPath(folder.Path() / "Perf.rmproj");
    if (!document.SetRoot(TestNewProject::Create(document)))
        return 1;
    auto* gamesData = FindChild<GamesData>(*document.Root());
    GDItem* systemsItem = FindChild<RetroSystems>(*gamesData);
    const int perSystem = games / systems;
    std::vector<UniqueId> ids;
    int made = 0;
    for (const RetroSystemInfo& info : table->Systems())
    {
        if (made == systems)
            break;
        if (info.isArcade)
            continue;
        auto system = GDRegistry::Instance().Create<RetroSystem>(CreateMode::New);
        system->SetName(info.id);
        system->SetSystem(info.id);
        system->SetIsIncluded(true);
        ids.push_back(system->Id());
        RetroSystem* raw = system.get();
        (void)systemsItem->AddChild(std::move(system));
        const std::uint64_t base = static_cast<std::uint64_t>(made) * 1'000'000ull;
        for (int i = 0; i < perSystem; ++i)
        {
            auto game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
            game->SetName(TitleOf(base + static_cast<std::uint64_t>(i)));
            game->SetRomPath(std::format("./{}.sfc", i));
            game->SetIsIncluded(i % 4 != 0);
            game->SetRating(static_cast<float>((i * 37) % 100) / 100.0f);
            game->SetOurRanking(i % 3 == 0 ? -1 : (i * 7919) % perSystem);
            game->SetDeveloper(i % 11 == 0 ? "Nintendo EAD" : "Some Studio");
            game->SetIsFavorite(i % 5 == 0);
            game->SetIsKidGame(i % 7 == 0);
            (void)raw->AddChild(std::move(game));
        }
        ++made;
    }
    std::printf("generated %d games in %d systems in %.3f s\n", made * perSystem, made, generate.Seconds());
    GDCommandStack stack;
    // The included-games cache is asked after each command, as the tree would: its cost is part of what a user sees.
    for (const std::vector<UniqueId>& scope : {std::vector<UniqueId>{ids.front()}, ids})
    {
        const char* name = scope.size() == 1 ? "1 system" : "all systems";
        std::printf("--- scope: %s (%zu games) ---\n", name, scope.size() == 1 ? static_cast<std::size_t>(perSystem) : static_cast<std::size_t>(made) * perSystem);
        for (BulkCommandKind kind : {BulkCommandKind::ExcludeAll, BulkCommandKind::IncludeAll, BulkCommandKind::ExcludeLowRated, BulkCommandKind::OrderAlphabetically,
                                     BulkCommandKind::OrderByRanking, BulkCommandKind::CopyFavorites, BulkCommandKind::ClearFavorites, BulkCommandKind::CopyKidGames,
                                     BulkCommandKind::ClearKidGames})
        {
            Measure(document, stack, scope, kind, name);
            PerfTimer count;
            const std::string shown = gamesData->TreeCell(RetroTreeColumns::Games).text;
            std::printf("    included count after (cache rebuild) %.3f s = %s\n", count.Seconds(), shown.c_str());
        }
    }
    if (perSystem <= 6000)
    {
        // The reference: ordering the first system by the library's move command, one GDMoveCommand per game that is not in its place, in one
        // transaction (what GDReorderChildrenCommand replaces).
        auto* system = dynamic_cast<RetroSystem*>(document.Find(ids.front()));
        std::vector<GDItem*> desired;
        for (const auto& child : system->Children())
            desired.push_back(child.get());
        std::ranges::sort(desired, [](const GDItem* a, const GDItem* b) { return a->Name() > b->Name(); });
        const double before = static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte;
        PerfTimer timer;
        std::size_t moves = 0;
        {
            GDTransaction transaction(stack, "Order by moves");
            for (std::size_t i = 0; i < desired.size(); ++i)
            {
                if (system->Children()[i].get() == desired[i])
                    continue;
                auto move = GDMoveCommand::Create(*desired[i], *system, i);
                if (!move)
                    break;
                transaction.Execute(std::move(*move));
                ++moves;
            }
            transaction.Commit();
        }
        const double seconds = timer.Seconds();
        std::printf("reference: GDMoveCommand reorder of %zu games (reverse name order): %zu moves, %.3f s, peak working set %.0f MB -> %.0f MB\n", desired.size(), moves, seconds,
                    before, static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
        PerfTimer undo;
        stack.Undo();
        std::printf("reference: undo of it %.3f s\n", undo.Seconds());
    }
    std::printf("peak working set: %.0f MB\n", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
    return 0;
}

} // namespace RetroManagerPerf
