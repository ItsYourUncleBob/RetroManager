// The project tree's columns, the cells RetroManager's classes answer, and the Hide Excluded command, on a real editor.
#define _CRT_SECURE_NO_WARNINGS

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Application/GDEUserSettings.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroTreeColumns.h"
#include "GDSetPropertyCommand.h"
#include "JsonValue.h"
#include "Value.h"
#include "Menus/GDEMenuBar.h"
#include "Menus/GDEMenuModel.h"
#include "Models/GDETreeModel.h"
#include "Tree/GDEProjectTree.h"
#include "Tree/GDEProjectTreeModel.h"
#include "UiTestSupport.h"
#include "Views/RetroEditorExtensions.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// The tree of the fixture's editor with the extensions installed.
struct TreeWorld
{
    UiFixture f;
    GDEProjectTree* tree = nullptr;
    GDEProjectTreeModel* model = nullptr;

    TreeWorld()
    {
        RetroEditorExtensions::Install(*f.editor);
        tree = f.editor->ProjectTree();
        REQUIRE(tree != nullptr);
        model = &tree->Model();
        f.editor->Application().ProcessPending();
    }

    GDETreeNodeId NodeOf(std::string_view path) const { return model->NodeFor(&f.Find(path)); }

    int ColumnIndex(std::string_view id) const
    {
        const std::vector<GDETreeColumn>& columns = tree->Columns();
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            if (columns[i].id == id)
                return static_cast<int>(i);
        }
        return -1;
    }

    GDETreeCellContent Cell(std::string_view path, std::string_view column) const
    {
        const int index = ColumnIndex(column);
        REQUIRE(index >= 0);
        return model->NodeCell(NodeOf(path), index);
    }

    bool Shown(std::string_view path) const
    {
        const std::vector<GDETreeNodeId> shown = model->ShownNodes();
        return std::ranges::find(shown, NodeOf(path)) != shown.end();
    }

    void SetIncluded(std::string_view path, bool included)
    {
        auto command = GDSetPropertyCommand::Create(f.Find(path), "IsIncluded", Value::From(included));
        REQUIRE(command.has_value());
        f.editor->Stack().Execute(std::move(*command));
        f.editor->Application().ProcessPending();
    }

    GDECommand& HideCommand() const
    {
        GDECommand* command = f.editor->Application().Commands().Find(RetroEditorExtensions::HideExcludedCommandId);
        REQUIRE(command != nullptr);
        return *command;
    }
};

} // namespace

TEST_CASE("The two columns are declared once, with the widths, alignments and tool tips of the design")
{
    TreeWorld w;
    REQUIRE(w.tree->Columns().size() == 2);
    const GDETreeColumn& included = w.tree->Columns()[0];
    CHECK(included.id == RetroTreeColumns::Included);
    CHECK(included.alignment == GDEAlignment::HCenter);
    CHECK(included.toolTip == "Not included");
    const GDETreeColumn& games = w.tree->Columns()[1];
    CHECK(games.id == RetroTreeColumns::Games);
    CHECK(games.alignment == GDEAlignment::Right);
    CHECK(games.toolTip == "Included games");
    CHECK(games.width >= 40.0f); // "50000"
}

TEST_CASE("Install is safe to call twice")
{
    TreeWorld w;
    RetroEditorExtensions& first = RetroEditorExtensions::Install(*w.f.editor);
    const int menuCount = w.f.editor->MenuBar().MenuCount();
    RetroEditorExtensions& second = RetroEditorExtensions::Install(*w.f.editor);
    CHECK(&first == &second);
    CHECK(w.tree->Columns().size() == 2);
    CHECK(w.f.editor->MenuBar().MenuCount() == menuCount);
    CHECK(w.f.editor->MenuBar().FindMenu("Collection") >= 0);
    // One entry in the context menu of Systems.
    w.f.editor->Selection().Set({&w.f.Find("Games/Systems")});
    w.f.Settle();
    GDEMenuModel menu;
    w.tree->BuildMenu("ProjectTreeContext", menu);
    const auto entries = std::ranges::count_if(
        menu.Items(), [](const GDEMenuItem& item) { return item.commandId == RetroEditorExtensions::AddSystemsCommandId; });
    CHECK(entries == 1);
}

TEST_CASE("The cells of the project tree: an X for what is not included, the counts for systems and Games")
{
    TreeWorld w;
    // The sample: snes (Example Quest included, Sample Racer not), nes (Demo Puzzle).
    CHECK(w.Cell("Games/Systems/snes/Sample Racer", RetroTreeColumns::Included).icon == "close");
    CHECK(w.Cell("Games/Systems/snes/Example Quest", RetroTreeColumns::Included).icon.empty());
    CHECK(w.Cell("Games/Systems/snes", RetroTreeColumns::Included).icon.empty());
    CHECK(w.Cell("Games/Systems/snes", RetroTreeColumns::Games).text == "1");
    CHECK(w.Cell("Games/Systems/nes", RetroTreeColumns::Games).text == "1");
    CHECK(w.Cell("Games", RetroTreeColumns::Games).text == "2");
    CHECK(w.Cell("Games/Systems", RetroTreeColumns::Games).text.empty());
    CHECK(w.Cell("Games/Systems/snes/Example Quest", RetroTreeColumns::Games).text.empty());
    CHECK(w.model->IsNodeDimmed(w.NodeOf("Games/Systems/snes/Sample Racer")));
    CHECK_FALSE(w.model->IsNodeDimmed(w.NodeOf("Games/Systems/snes/Example Quest")));

    // An edit through the editor's stack changes the cells.
    w.SetIncluded("Games/Systems/snes", false);
    CHECK(w.Cell("Games/Systems/snes", RetroTreeColumns::Included).icon == "close");
    CHECK(w.Cell("Games/Systems/snes", RetroTreeColumns::Games).text.empty());
    CHECK(w.Cell("Games/Systems/snes/Example Quest", RetroTreeColumns::Included).icon == "close");
    CHECK(w.Cell("Games", RetroTreeColumns::Games).text == "1");
    w.f.editor->Stack().Undo();
    CHECK(w.Cell("Games", RetroTreeColumns::Games).text == "2");
}

TEST_CASE("Hide Excluded hides an excluded game, and an excluded system with its games, and shows them again")
{
    TreeWorld w;
    GDECommand& command = w.HideCommand();
    CHECK(command.IsCheckable());
    CHECK(command.Label() == "Hide Excluded");
    CHECK_FALSE(command.IsChecked());
    CHECK_FALSE(w.tree->HidesInactive());
    CHECK(w.Shown("Games/Systems/snes/Sample Racer"));

    command.Execute();
    CHECK(command.IsChecked());
    CHECK(w.tree->HidesInactive());
    CHECK_FALSE(w.Shown("Games/Systems/snes/Sample Racer"));
    CHECK(w.Shown("Games/Systems/snes/Example Quest"));
    CHECK(w.Shown("Games/Systems/nes"));

    w.SetIncluded("Games/Systems/nes", false);
    CHECK_FALSE(w.Shown("Games/Systems/nes"));
    CHECK_FALSE(w.Shown("Games/Systems/nes/Demo Puzzle")); // included itself, hidden with its system

    command.Execute();
    CHECK_FALSE(command.IsChecked());
    CHECK(w.Shown("Games/Systems/snes/Sample Racer"));
    CHECK(w.Shown("Games/Systems/nes"));
    CHECK(w.Shown("Games/Systems/nes/Demo Puzzle"));
}

TEST_CASE("Hide Excluded is in the Collection menu and its state is kept in the user settings")
{
    TreeWorld w;
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*w.f.editor);
    GDEMenuModel model;
    extensions.BuildMenu("Collection", model);
    CHECK(model.IndexOfCommand(std::string(RetroEditorExtensions::HideExcludedCommandId)) >= 0);

    CHECK(w.f.editor->Settings().FindSection(RetroEditorExtensions::SettingsSection) == nullptr);
    w.HideCommand().Execute();
    const JsonValue* stored = w.f.editor->Settings().FindSection(RetroEditorExtensions::SettingsSection);
    REQUIRE(stored != nullptr);
    REQUIRE(stored->Find("hideExcluded") != nullptr);
    CHECK(stored->Find("hideExcluded")->AsBool());

    // The next start reads it back.
    RetroEditorExtensions::Uninstall();
    RetroEditorExtensions::Install(*w.f.editor);
    CHECK(w.tree->HidesInactive());
}

TEST_CASE("Hide Excluded keeps the other keys of its settings section")
{
    TreeWorld w;
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*w.f.editor);
    (void)extensions;
    w.f.editor->Settings().SetSection(std::string(RetroEditorExtensions::SettingsSection),
                                      JsonValue::Object({{"somethingElse", JsonValue::String("kept")}, {"hideExcluded", JsonValue::Bool(false)}}));
    w.HideCommand().Execute();
    const JsonValue* stored = w.f.editor->Settings().FindSection(RetroEditorExtensions::SettingsSection);
    REQUIRE(stored != nullptr);
    REQUIRE(stored->Find("somethingElse") != nullptr);
    CHECK(stored->Find("somethingElse")->AsString() == "kept");
    REQUIRE(stored->Find("hideExcluded") != nullptr);
    CHECK(stored->Find("hideExcluded")->AsBool());
    w.HideCommand().Execute();
    stored = w.f.editor->Settings().FindSection(RetroEditorExtensions::SettingsSection);
    REQUIRE(stored != nullptr);
    CHECK(stored->Find("somethingElse") != nullptr);
    CHECK_FALSE(stored->Find("hideExcluded")->AsBool());
    CHECK(stored->Members().size() == 2);
}

TEST_CASE("The property header names the real class")
{
    UiFixture f;
    f.Select("Games/Systems/snes");
    CHECK(f.panel->Binder().TypeSummary() == "RetroSystem");
    f.Select("Games/Systems/snes/Example Quest");
    CHECK(f.panel->Binder().TypeSummary() == "RetroGame");
    f.Select("Games");
    CHECK(f.panel->Binder().TypeSummary() == "GamesData");
}
