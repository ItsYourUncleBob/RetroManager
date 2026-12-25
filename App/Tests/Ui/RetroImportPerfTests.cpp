// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "Curation/BulkCommandNames.h"
#include "Curation/BulkService.h"
#include "Data/Games/RetroSystem.h"
#include "GDCommandStack.h"
#include "Tree/GDEProjectTree.h"
#include "Tree/GDEProjectTreeModel.h"
#include "UiImportFixture.h"
#include "Views/RetroBulkCommands.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDETreeView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

// The cost of Import Data, its undo and redo, and of the bulk commands on a system of RETRO_PERF_GAMES ROM files (default 5000), through the
// real editor (project tree, property panel and tables listening) on SDL's dummy video driver, with the project tree expanded, with Hide
// Excluded on, and with the system collapsed. Does nothing unless the environment variable RETRO_PERF is set; the numbers are printed
// (Release is the build to measure; see Docs/Design/Curation.md, "Measurements").
namespace
{

bool PerfEnabled()
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool set = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    return set;
}

int GameCountFromEnvironment()
{
    char* value = nullptr;
    std::size_t length = 0;
    int games = 5000;
    if (_dupenv_s(&value, &length, "RETRO_PERF_GAMES") == 0 && value != nullptr)
        games = std::atoi(value);
    std::free(value);
    return games;
}

class Clock
{
public:
    double Seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count(); }
    void Restart() { m_start = std::chrono::steady_clock::now(); }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

// The main-thread work of a step: the sum of the loop iterations (events, job steps, one frame) and the longest one.
struct Stalls
{
    double total = 0.0;
    double longest = 0.0;

    void Note(double seconds)
    {
        total += seconds;
        longest = std::max(longest, seconds);
    }
};

// Runs the loop as the application does, one frame per iteration, until the job runner is idle; waiting for a worker is not counted.
bool RunLoop(UiImportFixture& f, Stalls& stalls)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(300);
    do
    {
        Clock clock;
        f.ui.editor->Application().ProcessPending();
        f.ui.editor->RunFrames(1);
        stalls.Note(clock.Seconds());
        if (f.ui.editor->Application().Jobs().IsIdle())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < end);
    return f.ui.editor->Application().Jobs().IsIdle();
}

void Say(const char* what, double wall, const Stalls& stalls)
{
    std::printf("  %-44s wall %8.3f s   main thread %8.3f s   longest stall %8.3f s\n", what, wall, stalls.total, stalls.longest);
}

enum class StackStep
{
    Undo,
    Redo
};

// An undo or redo through the editor's stack with one frame after it: the main-thread time of both.
void Timed(UiImportFixture& f, const char* what, StackStep step)
{
    Stalls stalls;
    Clock wall;
    Clock clock;
    if (step == StackStep::Undo)
        f.ui.editor->Stack().Undo();
    else
        f.ui.editor->Stack().Redo();
    stalls.Note(clock.Seconds());
    clock.Restart();
    f.ui.editor->Application().ProcessPending();
    f.ui.editor->RunFrames(1);
    stalls.Note(clock.Seconds());
    Say(what, wall.Seconds(), stalls);
}

enum class TreeState
{
    Expanded,
    HideExcluded,
    Collapsed
};

void RunImportCase(TreeState state, const char* title, int games)
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.editor->Selection().Clear();
    // The ROM files the folder source finds (made up: a few bytes each).
    const std::filesystem::path roms = f.project.FilesRoot() / "share" / "roms" / "snes";
    for (int i = 0; i < games; ++i)
        TestImportProject::WriteFile(roms / ("Perf Game " + std::to_string((i * 7919) % games) + ".sfc"));
    std::printf("\n=== %s: Import Data of %d ROM files ===\n", title, games);
    GDEProjectTree& projectTree = *f.ui.editor->ProjectTree();
    GDETreeView& tree = *projectTree.Tree();
    if (state == TreeState::HideExcluded)
        f.ui.editor->ProjectTree()->SetHideInactive(true); // what the Hide Excluded command sets
    f.ui.Settle();
    tree.ExpandAll();
    f.ui.Settle();
    auto& snes = dynamic_cast<RetroSystem&>(f.ui.Find("Games/Systems/snes"));
    const GDETreeNodeId snesNode = GDEProjectTreeModel::NodeOfObject(&snes);
    {
        // A first import brings the two games of the game list, so that the system can be expanded; it is undone, the tree remembers.
        Stalls ignored;
        f.extensions->Services().ImportData();
        REQUIRE(RunLoop(f, ignored));
        tree.Expand(snesNode);
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        if (state == TreeState::Collapsed)
            tree.Collapse(snesNode);
        f.ui.Settle();
    }

    {
        Stalls stalls;
        Clock wall;
        f.extensions->Services().ImportData();
        stalls.Note(wall.Seconds());
        const bool finished = RunLoop(f, stalls);
        Say("Import Data (to the end of its jobs)", wall.Seconds(), stalls);
        REQUIRE(finished);
    }
    std::printf("  (the system holds %zu games, %zu rows in the tree)\n", snes.Children().size(), static_cast<std::size_t>(tree.VisibleRowCount()));
    Timed(f, "undo of the import", StackStep::Undo);
    Timed(f, "redo of the import", StackStep::Redo);
}

// The bulk commands (Exclude All, Include All) through the editor with Hide Excluded on, as a job in slices (the limit of the product) and
// all at once: what the synchronous limit buys.
void RunBulkLimitCase(int games)
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.editor->Selection().Clear();
    const std::filesystem::path roms = f.project.FilesRoot() / "share" / "roms" / "snes";
    for (int i = 0; i < games; ++i)
        TestImportProject::WriteFile(roms / ("Perf Game " + std::to_string((i * 7919) % games) + ".sfc"));
    f.ui.editor->ProjectTree()->SetHideInactive(true); // what the Hide Excluded command sets
    f.ui.Settle();
    f.ui.editor->ProjectTree()->Tree()->ExpandAll();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs(std::chrono::seconds(300)));
    auto& snes = dynamic_cast<RetroSystem&>(f.ui.Find("Games/Systems/snes"));
    f.ui.editor->ProjectTree()->Tree()->Expand(GDEProjectTreeModel::NodeOfObject(&snes));
    f.ui.editor->Selection().Set({&snes});
    f.ui.Settle();
    std::printf("\n=== Bulk commands on %zu games, Hide Excluded on, project tree expanded ===\n", snes.Children().size());
    for (const std::size_t limit : {RetroBulkCommands::DefaultSynchronousLimit, static_cast<std::size_t>(100'000)})
    {
        f.extensions->Bulk().SetSynchronousLimit(limit);
        std::printf("  synchronous limit %zu steps:\n", limit);
        for (const BulkCommandKind kind : {BulkCommandKind::ExcludeAll, BulkCommandKind::IncludeAll})
        {
            Stalls stalls;
            Clock wall;
            f.extensions->Bulk().Run(kind);
            stalls.Note(wall.Seconds());
            REQUIRE(RunLoop(f, stalls));
            const std::string label(BulkCommandNames::Label(kind));
            Say(label.c_str(), wall.Seconds(), stalls);
            if (f.ui.editor->Stack().CanUndo())
                Timed(f, "  undo of it", StackStep::Undo);
        }
    }
}

} // namespace

TEST_CASE("[perf] Import Data, undo and redo on a big system, with the tree expanded, hiding excluded games, and collapsed" * doctest::skip(!PerfEnabled()))
{
    const int games = GameCountFromEnvironment();
    RunImportCase(TreeState::Expanded, "project tree expanded, Hide Excluded off", games);
    RunImportCase(TreeState::HideExcluded, "project tree expanded, Hide Excluded on", games);
    RunImportCase(TreeState::Collapsed, "the system collapsed, Hide Excluded off", games);
}

TEST_CASE("[perf] the bulk commands with Hide Excluded on, as a job and all at once" * doctest::skip(!PerfEnabled()))
{
    RunBulkLimitCase(GameCountFromEnvironment());
}
