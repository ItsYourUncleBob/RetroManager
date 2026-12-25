#include "Perf/FilterPerf.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "Curation/ListFilterRunner.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMainThreadQueue.h"
#include "GDRegistry.h"
#include "GDWorkerPool.h"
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

void Report(const std::string& name, double value, const char* unit)
{
    std::printf("%s: %.3f %s\n", name.c_str(), value, unit);
}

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

// Made-up title number `id`: three or four words from small lists, so that titles share words (as real ones do) and stay unique by number.
std::string TitleOf(std::uint64_t id)
{
    static const char* const First[] = {"Super", "Mega", "Turbo", "Royal", "Crystal", "Shadow", "Neon", "Iron", "Golden", "Silent"};
    static const char* const Second[] = {"Dragon", "Racer", "Knight", "Quest", "Fighter", "Island", "Pilot", "Garden", "Tower", "Voyage"};
    static const char* const Third[] = {"World", "Legends", "Arena", "Chronicles", "Tactics", "Rally", "Saga", "Heroes"};
    return std::format("{} {} {} {}", First[id % 10], Second[(id / 10) % 10], Third[(id / 100) % 8], id);
}

struct RunTimes : SignalReceiver
{
    bool finished = false;
    ListFilterResult result;
    void OnFinished(const ListFilterResult& value)
    {
        finished = true;
        result = value;
    }
};

// One filter on this thread's queue; returns the longest main-thread stall (Start or one Drain).
double RunFilter(GDWorkerPool& pool, GDMainThreadQueue& queue, GDDocument& document, GDCommandStack& stack, const RetroSystemTable& table, const ListFilterRequest& request,
                 RunTimes& times, double& wall)
{
    times.finished = false;
    ListFilterRunner runner(pool, queue, document, stack, request, table);
    runner.SetUseLaunchBox(false);
    runner.Finished.Connect(&times, &RunTimes::OnFinished);
    PerfTimer total;
    runner.Start();
    double longest = total.Seconds();
    while (!times.finished)
    {
        PerfTimer drain;
        const std::size_t ran = queue.Drain();
        const double seconds = drain.Seconds();
        if (ran != 0)
            longest = std::max(longest, seconds);
        else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    wall = total.Seconds();
    return longest;
}

} // namespace

int FilterPhase(int games, int systems, int lines)
{
    const std::filesystem::path assets(RETRO_ASSETS_DIR);
    const std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(assets / "Data" / "Systems.json");
    if (!table)
    {
        std::fprintf(stderr, "the system table did not load: %s\n", table.error().ToString().c_str());
        return 1;
    }
    TestFolder folder("FilterPerf");
    PerfTimer generate;
    GDDocument document("FilterPerf");
    document.SetPath(folder.Path() / "Perf.rmproj");
    if (!document.SetRoot(TestNewProject::Create(document)))
        return 1;
    GDItem* systemsItem = FindChild<RetroSystems>(*FindChild<GamesData>(*document.Root()));
    const int perSystem = games / systems;
    std::vector<UniqueId> ids;
    std::vector<std::filesystem::path> lists;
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
            const std::string title = TitleOf(base + static_cast<std::uint64_t>(i));
            game->SetName(title + " (USA)");
            game->SetRomPath("./" + title + ".sfc");
            game->SetIsIncluded(true);
            (void)raw->AddChild(std::move(game));
        }
        // The list: two thirds name games (spread over the system), a tenth of the lines have an alias, the rest name nothing.
        std::string text = "# made-up list\n";
        for (int line = 0; line < lines; ++line)
        {
            if (line % 3 == 2)
            {
                text += std::format("Nonexistent Title Number {} Of Nothing\n", base + static_cast<std::uint64_t>(line));
                continue;
            }
            const std::uint64_t pick = base + (static_cast<std::uint64_t>(line) * 7919ull) % static_cast<std::uint64_t>(perSystem);
            text += TitleOf(pick);
            if (line % 10 == 0)
                text += std::format(":Alias Name {}", line);
            text += "\n";
        }
        const std::filesystem::path list = folder.Path() / "lists" / (info.id + ".txt");
        std::filesystem::create_directories(list.parent_path());
        std::ofstream(list, std::ios::binary) << text;
        lists.push_back(list);
        ++made;
    }
    Report("generate project and lists", generate.Seconds(), "s");
    Report("games", static_cast<double>(made) * static_cast<double>(perSystem), "games");
    Report("systems", static_cast<double>(made), "systems");
    Report("list lines", static_cast<double>(lines), "lines");

    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    GDCommandStack stack;
    double slowestPlan = 0.0;
    double totalPlan = 0.0;
    double slowestWall = 0.0;
    double totalWall = 0.0;
    double longestStall = 0.0;
    double slowestApply = 0.0;
    std::size_t changed = 0;
    std::size_t matched = 0;
    for (std::size_t i = 0; i < ids.size(); ++i)
    {
        ListFilterRequest request;
        request.system = ids[i];
        request.listFile = lists[i];
        RunTimes times;
        double wall = 0.0;
        longestStall = std::max(longestStall, RunFilter(pool, queue, document, stack, *table, request, times, wall));
        if (times.result.failed)
        {
            std::fprintf(stderr, "filter failed: %s\n", times.result.error.c_str());
            return 1;
        }
        slowestPlan = std::max(slowestPlan, times.result.planSeconds);
        totalPlan += times.result.planSeconds;
        slowestApply = std::max(slowestApply, times.result.applySeconds);
        slowestWall = std::max(slowestWall, wall);
        totalWall += wall;
        changed += times.result.gamesChanged;
        matched += times.result.matched;
    }
    const double runs = static_cast<double>(ids.size());
    Report("filter runs", runs, "runs");
    Report("plan, average", totalPlan / runs, "s");
    Report("plan, slowest", slowestPlan, "s");
    Report("apply, slowest", slowestApply, "s");
    Report("wall, average", totalWall / runs, "s");
    Report("wall, slowest", slowestWall, "s");
    Report("longest main-thread stall of any run", longestStall, "s");
    Report("entries matched, all runs", static_cast<double>(matched), "entries");
    Report("games changed, all runs", static_cast<double>(changed), "games");
    Report("undo steps", static_cast<double>(stack.Count()), "steps");

    PerfTimer undo;
    stack.Undo();
    Report("undo of the last filter", undo.Seconds(), "s");
    PerfTimer redo;
    stack.Redo();
    Report("redo of the last filter", redo.Seconds(), "s");

    RunTimes repeat;
    double wall = 0.0;
    ListFilterRequest again;
    again.system = ids.back();
    again.listFile = lists.back();
    const std::size_t stepsBefore = stack.Count();
    const double stall = RunFilter(pool, queue, document, stack, *table, again, repeat, wall);
    Report("repeat run wall", wall, "s");
    Report("repeat run longest main-thread stall", stall, "s");
    Report("repeat run games changed", static_cast<double>(repeat.result.gamesChanged), "games");
    Report("repeat run added undo steps", static_cast<double>(stack.Count() - stepsBefore), "steps");
    std::printf("peak working set: %.0f MB\n", static_cast<double>(PerfProcess::PeakWorkingSetBytes()) / Megabyte);
    return 0;
}

} // namespace RetroManagerPerf
