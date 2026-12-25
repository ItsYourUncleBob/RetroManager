// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"
#include "Docking/GDEDockLayout.h"
#include "Tree/GDEProjectTree.h"
#include "Widgets/GDETreeView.h"
#include "Docking/GDEDockPanel.h"
#include "GDRegistry.h"
#include "Curation/BulkCommandNames.h"
#include "Curation/BulkService.h"
#include "Panels/GDETablePanel.h"
#include "UiImportFixture.h"
#include "Views/RetroBulkCommands.h"
#include "Views/RetroGamesTablePanel.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDETableView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

// The measurement of the Games panel and of the bulk commands with a real editor (project tree, property panel and both tables listening),
// on a system of RETRO_PERF_GAMES generated games (default 5000). Does nothing unless the environment variable RETRO_PERF is set; the numbers
// are printed (Release is the build to measure; see Docs/Design/Curation.md).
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

void Say(const char* what, double seconds)
{
    std::printf("  %-58s %8.3f s\n", what, seconds);
}


// Each bulk command on the selected system with the editor listening: the command, the frame after it, its undo and the frame after that.
void MeasureCommands(UiImportFixture& f, const char* state)
{
    std::printf("  --- %s ---\n", state);
    for (BulkCommandKind kind : {BulkCommandKind::ExcludeAll, BulkCommandKind::IncludeAll, BulkCommandKind::ExcludeLowRated, BulkCommandKind::OrderAlphabetically,
                                 BulkCommandKind::OrderByRanking, BulkCommandKind::CopyFavorites})
    {
        const std::string label(BulkCommandNames::Label(kind));
        Clock clock;
        f.extensions->Bulk().Run(kind);
        const double run = clock.Seconds();
        clock.Restart();
        f.ui.editor->RunFrames(1);
        const double frame = clock.Seconds();
        const BulkResult& result = f.extensions->Bulk().LastResult();
        const bool changed = result.gamesChanged + result.systemsReordered != 0;
        clock.Restart();
        if (changed)
            f.ui.editor->Stack().Undo();
        const double undo = clock.Seconds();
        clock.Restart();
        f.ui.editor->RunFrames(1);
        const double undoFrame = clock.Seconds();
        std::printf("  %-22s command %7.3f s, next frame %6.3f s, undo %7.3f s, next frame %6.3f s (%zu games changed, %zu systems reordered)\n", label.c_str(), run,
                    frame, undo, undoFrame, result.gamesChanged, result.systemsReordered);
    }
}

} // namespace

TEST_CASE("[perf] the Games panel and the bulk commands on a big system" * doctest::skip(!PerfEnabled()))
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs());
    auto& snes = dynamic_cast<RetroSystem&>(f.ui.Find("Games/Systems/snes"));
    const int games = GameCountFromEnvironment();
    Clock clock;
    for (int i = 0; i < games; ++i)
    {
        auto game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
        game->SetName("Game " + std::to_string((i * 7919) % games));
        game->SetRomPath("./game" + std::to_string(i) + ".sfc");
        game->SetIsIncluded(i % 4 != 0);
        game->SetRating(static_cast<float>((i * 37) % 100) / 100.0f);
        game->SetOurRanking(i % 3 == 0 ? -1 : i);
        game->SetRegion(i % 2 == 0 ? "us" : "eu");
        REQUIRE(snes.AddChild(std::move(game)).has_value());
    }
    f.ui.Settle();
    std::printf("\n%d games in snes (the project tree, both tables and the property panel are listening)\n", games);
    Say("adding the games (with the editor listening)", clock.Seconds());

    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.editor->ShowPanel(RetroGamesTablePanel::PanelId, false);
    clock.Restart();
    f.ui.editor->Selection().Set({&snes});
    f.ui.Settle();
    f.ui.editor->RunFrames(1);
    Say("Games panel: select the system and draw the first frame", clock.Seconds());
    REQUIRE(panel.Model().RowCount() >= games);
    clock.Restart();
    f.ui.editor->RunFrames(20);
    Say("Games panel: one frame, average of 20 (table visible)", clock.Seconds() / 20.0);
    clock.Restart();
    panel.Table()->SortBy(RetroGamesTableModel::NameColumn, true);
    f.ui.editor->RunFrames(1);
    Say("Games panel: sort by Name and draw", clock.Seconds());
    clock.Restart();
    panel.Table()->SortBy(RetroGamesTableModel::RatingColumn, false);
    f.ui.editor->RunFrames(1);
    Say("Games panel: sort by Rating and draw", clock.Seconds());
    clock.Restart();
    panel.Table()->SortBy(RetroGamesTableModel::RankingColumn, true);
    f.ui.editor->RunFrames(1);
    Say("Games panel: sort by Ranking and draw", clock.Seconds());
    clock.Restart();
    panel.Table()->SelectAll();
    f.ui.Settle();
    Say("Games panel: select all rows (the editor selection follows)", clock.Seconds());
    clock.Restart();
    (void)panel.SetSelectedIncluded(false);
    f.ui.Settle();
    Say("Games panel: exclude all selected rows (one transaction)", clock.Seconds());
    clock.Restart();
    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    Say("  undo of it", clock.Seconds());
    panel.Table()->ClearSelection();
    f.ui.Settle();

    // The library's own table panel on the same system, for comparison: it shows every property of a game as a column.
    GDEDockPanel* libraryDock = f.ui.editor->Layout().FindPanel(GDEEditorApplication::TablePanelId);
    GDETablePanel* libraryPanel = libraryDock != nullptr ? dynamic_cast<GDETablePanel*>(libraryDock->Content()) : nullptr;
    if (libraryPanel == nullptr && libraryDock != nullptr && libraryDock->Content() != nullptr)
    {
        for (const auto& child : libraryDock->Content()->Children())
        {
            if (auto* found = dynamic_cast<GDETablePanel*>(child.get()))
                libraryPanel = found;
        }
    }
    if (libraryPanel != nullptr)
    {
        GDETablePanel& library = *libraryPanel;
        f.ui.editor->ShowPanel(GDEEditorApplication::TablePanelId, false);
        clock.Restart();
        f.ui.editor->Selection().Set({&snes});
        f.ui.Settle();
        f.ui.editor->RunFrames(1);
        Say("library Table panel: show the system and draw the first frame", clock.Seconds());
        std::printf("  (library table: %d columns, %d rows)\n", library.Model().ColumnCount(), library.Model().RowCount());
        clock.Restart();
        f.ui.editor->RunFrames(20);
        Say("library Table panel: one frame, average of 20", clock.Seconds() / 20.0);
        clock.Restart();
        library.Table()->SortBy(1, true);
        f.ui.editor->RunFrames(1);
        Say("library Table panel: sort by a column and draw", clock.Seconds());
    }
    else
        std::printf("  (the library Table panel was not found)\n");
    f.ui.editor->ShowPanel(RetroGamesTablePanel::PanelId, false);
    f.ui.Settle();

    // The bulk commands through the command with the editor listening: first with the system expanded in the project tree (its games are
    // rows of the tree), then with the tree collapsed.
    f.extensions->Bulk().SetSynchronousLimit(10'000'000);
    f.ui.editor->Selection().Set({&snes});
    f.ui.Settle();
    MeasureCommands(f, "project tree: the system expanded");
    f.ui.editor->ProjectTree()->Tree()->CollapseAll();
    f.ui.editor->Selection().Set({&snes});
    f.ui.Settle();
    MeasureCommands(f, "project tree: collapsed");
}
