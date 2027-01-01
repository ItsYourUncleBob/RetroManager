// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"
#include "Docking/GDEDockLayout.h"
#include "GDCommandStack.h"
#include "GDItem.h"
#include "GDRegistry.h"
#include "GDRemoveCommand.h"
#include "GDRenameCommand.h"
#include "UiImportFixture.h"
#include "Views/RetroBulkCommands.h"
#include "Views/RetroGamesTablePanel.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDESearchField.h"
#include "Widgets/GDETableView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Imports the two snes games ("Folder Quest" and "Other Game") with the Import Data command and adds some more, made up.
void Prepare(UiImportFixture& f, int extra = 0)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs());
    auto& snes = dynamic_cast<RetroSystem&>(f.ui.Find("Games/Systems/snes"));
    for (int i = 0; i < extra; ++i)
    {
        auto game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
        game->SetName("Extra " + std::string(1, static_cast<char>('A' + i)));
        game->SetRomPath("./extra" + std::to_string(i) + ".sfc");
        game->SetIsIncluded(i % 2 == 0);
        game->SetOurRanking(i % 3 == 0 ? -1 : i);
        game->SetRating(static_cast<float>(i) / 10.0f);
        REQUIRE(snes.AddChild(std::move(game)).has_value());
    }
    f.ui.Settle();
}

std::vector<std::string> Column(RetroGamesTablePanel& panel, int column)
{
    std::vector<std::string> cells;
    for (int row = 0; row < panel.Model().RowCount(); ++row)
        cells.push_back(panel.Model().CellText(row, column));
    return cells;
}

RetroGame& Game(UiImportFixture& f, std::string_view path)
{
    return dynamic_cast<RetroGame&>(f.ui.Find(path));
}

std::string ShownCount(UiImportFixture& f)
{
    return dynamic_cast<GamesData&>(f.ui.Find("Games")).TreeCell(RetroTreeColumns::Games).text;
}

GDEKeyEvent Key(GDEKey key)
{
    GDEKeyEvent event;
    event.key = key;
    return event;
}

} // namespace

TEST_CASE("The Games panel is a fixed tab of the layout and starts empty")
{
    UiImportFixture f;
    REQUIRE(f.ui.editor->Layout().FindPanel(RetroGamesTablePanel::PanelId) != nullptr);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.editor->Selection().Clear();
    f.ui.Settle();
    CHECK(panel.System() == nullptr);
    CHECK(panel.Model().RowCount() == 0);
    CHECK(panel.Model().ColumnCount() == 8);
    std::vector<std::string> titles;
    for (int column = 0; column < panel.Model().ColumnCount(); ++column)
        titles.push_back(panel.Model().Column(column).title);
    CHECK(titles == std::vector<std::string>{"Name", "Included", "Ranking", "Rating", "Dump", "Region", "Source", "ROM"});
}

TEST_CASE("The Games panel shows the games of the selected system or of the system of the selected game")
{
    UiImportFixture f;
    Prepare(f, 4);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    REQUIRE(panel.System() != nullptr);
    CHECK(panel.System()->Name() == "snes");
    CHECK(panel.Model().RowCount() == 6);
    CHECK(Column(panel, RetroGamesTableModel::NameColumn)[0] == "Folder Quest");
    CHECK(panel.Label()->Text() == "snes: 6 games");

    f.ui.Select("Games/Systems/nes");
    CHECK(panel.System()->Name() == "nes");
    CHECK(panel.Model().RowCount() == 0);

    // A game of snes brings snes back and selects its row.
    f.ui.Select("Games/Systems/snes/Other Game");
    CHECK(panel.System()->Name() == "snes");
    REQUIRE(panel.Table()->SelectedRows().size() == 1);
    CHECK(panel.Model().GameAt(panel.Table()->SelectedRows().front())->Name() == "Other Game");

    // Something that is neither leaves the table as it is.
    f.ui.Select("Games/Games Config");
    CHECK(panel.System()->Name() == "snes");
    CHECK(panel.Table()->SelectedRows().empty());
}

TEST_CASE("Selecting rows of the table selects the games in the editor and leaves the system")
{
    UiImportFixture f;
    Prepare(f, 4);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    panel.Table()->SetSelectedRows({1, 3});
    f.ui.Settle();
    REQUIRE(f.ui.editor->Selection().Objects().size() == 2);
    CHECK(f.ui.editor->Selection().Objects()[0] == panel.Model().GameAt(1));
    CHECK(f.ui.editor->Selection().Objects()[1] == panel.Model().GameAt(3));
    CHECK(panel.System()->Name() == "snes");
    CHECK(panel.SelectedGames().size() == 2);
    panel.Table()->ClearSelection();
    CHECK(f.ui.editor->Selection().Objects().empty());
    CHECK(panel.System()->Name() == "snes");
}

TEST_CASE("Sorting is view state: it reorders the rows, not the project, and adds no undo step")
{
    UiImportFixture f;
    Prepare(f, 4);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    const std::vector<std::string> projectOrder = Column(panel, RetroGamesTableModel::NameColumn);
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    const bool dirtyBefore = f.ui.document->IsDirty();

    panel.Table()->SortBy(RetroGamesTableModel::NameColumn, false);
    std::vector<std::string> names = Column(panel, RetroGamesTableModel::NameColumn);
    CHECK(names.front() == "Other Game");
    CHECK(names.back() == "Extra A");
    CHECK(panel.Model().SortColumn() == RetroGamesTableModel::NameColumn);

    panel.Table()->SortBy(RetroGamesTableModel::NameColumn, true);
    names = Column(panel, RetroGamesTableModel::NameColumn);
    CHECK(names.front() == "Extra A");

    // Ranking: ranked first ascending (1, 2, 4 ...), the unranked ones last.
    panel.Table()->SortBy(RetroGamesTableModel::RankingColumn, true);
    const std::vector<std::string> ranks = Column(panel, RetroGamesTableModel::RankingColumn);
    CHECK(ranks == std::vector<std::string>{"1", "2", "", "", "", ""});
    panel.Table()->SortBy(RetroGamesTableModel::RankingColumn, false);
    CHECK(Column(panel, RetroGamesTableModel::RankingColumn).front().empty());

    panel.Table()->SortBy(RetroGamesTableModel::RatingColumn, false);
    CHECK(Column(panel, RetroGamesTableModel::RatingColumn).front() == "0.30");
    panel.Table()->SortBy(RetroGamesTableModel::IncludedColumn, true);
    CHECK(Column(panel, RetroGamesTableModel::IncludedColumn).front() == "No");
    CHECK(Column(panel, RetroGamesTableModel::IncludedColumn).back() == "Yes");

    // The project did not move.
    const auto& children = f.ui.Find("Games/Systems/snes");
    std::string order;
    for (const auto& child : dynamic_cast<const GDItem&>(children).Children())
        order += child->Name() + ";";
    CHECK(order == "Folder Quest;Other Game;Extra A;Extra B;Extra C;Extra D;");
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    CHECK(f.ui.document->IsDirty() == dirtyBefore);
    (void)projectOrder;
}

TEST_CASE("Included is changed with Space, Return on the cell and the context commands: one undo step, the tree and the counts follow")
{
    UiImportFixture f;
    Prepare(f, 4);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    const std::string before = ShownCount(f);
    RetroGame& quest = Game(f, "Games/Systems/snes/Folder Quest");
    REQUIRE(quest.IsIncluded());

    // One row, Space: excluded, with the X in the tree.
    panel.Table()->SetSelectedRows({0});
    f.ui.Settle();
    CHECK(panel.OnKeyDown(Key(GDEKey::Space)));
    CHECK_FALSE(quest.IsIncluded());
    CHECK(quest.TreeCell(RetroTreeColumns::Included).icon == "close");
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(f.ui.editor->Stack().UndoText().find("Exclude Folder Quest") != std::string::npos);
    CHECK(panel.Model().CellText(0, RetroGamesTableModel::IncludedColumn) == "No");
    CHECK(std::stoi(ShownCount(f)) == std::stoi(before) - 1);

    // Several rows: all take the opposite of the first row's value, in one step.
    panel.Table()->SetSelectedRows({0, 1, 2, 3});
    f.ui.Settle();
    const std::size_t undoMid = f.ui.editor->Stack().Position();
    CHECK(panel.OnKeyDown(Key(GDEKey::Space)));
    CHECK(quest.IsIncluded()); // the first row was excluded, so all become included
    for (int row = 0; row < 4; ++row)
        CHECK(panel.Model().GameAt(row)->IsIncluded());
    CHECK(f.ui.editor->Stack().Position() == undoMid + 1);

    // The context commands.
    panel.Table()->SetSelectedRows({0, 1});
    CHECK(panel.SetSelectedIncluded(false) == 2);
    CHECK_FALSE(panel.Model().GameAt(1)->IsIncluded());
    CHECK(panel.SetSelectedIncluded(false) == 0); // nothing to change: no undo step
    CHECK(f.ui.editor->Stack().Position() == undoMid + 2);
    panel.ExecuteCustomItem("RetroGamesContext", RetroGamesTablePanel::TagInclude);
    CHECK(panel.Model().GameAt(1)->IsIncluded());

    // Return on the Included cell of a row that is not selected toggles that row alone.
    panel.Table()->SetSelectedRows({2});
    f.ui.Settle();
    const bool fourth = panel.Model().GameAt(4)->IsIncluded();
    panel.Table()->CellActivated.Emit(4, RetroGamesTableModel::IncludedColumn);
    CHECK(panel.Model().GameAt(4)->IsIncluded() == !fourth);
    // On another column nothing happens.
    const std::size_t undoNow = f.ui.editor->Stack().Position();
    panel.Table()->CellActivated.Emit(4, RetroGamesTableModel::NameColumn);
    CHECK(f.ui.editor->Stack().Position() == undoNow);

    // Undo goes back through every step to the start.
    while (f.ui.editor->Stack().Position() > undoBefore)
        f.ui.editor->Stack().Undo();
    CHECK(ShownCount(f) == before);
    CHECK(quest.IsIncluded());
}

TEST_CASE("The rows follow games that are added, removed and undone, and the search filters by name")
{
    UiImportFixture f;
    Prepare(f, 0);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    CHECK(panel.Model().RowCount() == 2);

    panel.SetSearchText("quest");
    CHECK(panel.Model().RowCount() == 1);
    CHECK(panel.Label()->Text() == "snes: 1 of 2 games");
    panel.SetSearchText("");
    CHECK(panel.Model().RowCount() == 2);

    // Undo of the import takes the games away; redo brings them back.
    f.ui.editor->Selection().Set({&f.ui.Find("Games/Systems/snes")});
    while (f.ui.editor->Stack().CanUndo())
        f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(panel.Model().RowCount() == 0);
    while (f.ui.editor->Stack().CanRedo())
        f.ui.editor->Stack().Redo();
    f.ui.Settle();
    CHECK(panel.Model().RowCount() == 2);
}

TEST_CASE("A bulk command updates the rows of the table, and the order commands reorder the unsorted rows")
{
    UiImportFixture f;
    Prepare(f, 3);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    f.extensions->Bulk().ExcludeAll();
    for (int row = 0; row < panel.Model().RowCount(); ++row)
        CHECK(panel.Model().CellText(row, RetroGamesTableModel::IncludedColumn) == "No");
    f.extensions->Bulk().OrderAlphabetically();
    CHECK(Column(panel, RetroGamesTableModel::NameColumn) == std::vector<std::string>{"Extra A", "Extra B", "Extra C", "Folder Quest", "Other Game"});
    f.ui.editor->Stack().Undo();
    CHECK(Column(panel, RetroGamesTableModel::NameColumn).front() == "Folder Quest");
}

TEST_CASE("The table survives closing the project while it shows games")
{
    UiImportFixture f;
    Prepare(f, 2);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    REQUIRE(panel.Model().RowCount() == 4);
    f.CloseProject();
    CHECK(panel.System() == nullptr);
    CHECK(panel.Model().RowCount() == 0);
    CHECK(panel.Label()->Text() == "(select a system)");
}

TEST_CASE("The Source column names the source of the ROM, sorts the games of one source together and follows the source")
{
    UiImportFixture f;
    Prepare(f, 4);
    RetroGamesTablePanel& panel = f.extensions->GamesPanel();
    f.ui.Select("Games/Systems/snes");
    // The two imported games have a source, the added ones have none.
    const std::vector<std::string> sources = Column(panel, RetroGamesTableModel::SourceColumn);
    REQUIRE(sources.size() == 6);
    const std::string name = sources.front();
    REQUIRE_FALSE(name.empty());
    CHECK(sources.back().empty());

    panel.Table()->SortBy(RetroGamesTableModel::SourceColumn, true);
    CHECK(Column(panel, RetroGamesTableModel::SourceColumn) == std::vector<std::string>{"", "", "", "", name, name});
    panel.Table()->SortBy(RetroGamesTableModel::SourceColumn, false);
    CHECK(Column(panel, RetroGamesTableModel::SourceColumn) == std::vector<std::string>{name, name, "", "", "", ""});

    // A renamed source shows its new name, a removed one leaves the cells empty, and Undo brings it back.
    auto& source = dynamic_cast<GDItem&>(f.ui.Find("Games/Games Config/" + name));
    std::expected<std::unique_ptr<GDRenameCommand>, Error> rename = GDRenameCommand::Create(source, "Renamed Share");
    REQUIRE(rename.has_value());
    f.ui.editor->Stack().Execute(std::move(*rename));
    f.ui.Settle();
    CHECK(Column(panel, RetroGamesTableModel::SourceColumn).front() == "Renamed Share");
    std::expected<std::unique_ptr<GDRemoveCommand>, Error> remove = GDRemoveCommand::Create(source);
    REQUIRE(remove.has_value());
    f.ui.editor->Stack().Execute(std::move(*remove));
    f.ui.Settle();
    CHECK(Column(panel, RetroGamesTableModel::SourceColumn) == std::vector<std::string>(6));
    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(Column(panel, RetroGamesTableModel::SourceColumn).front() == "Renamed Share");
}
