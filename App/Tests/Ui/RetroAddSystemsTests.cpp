#define _CRT_SECURE_NO_WARNINGS

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Menus/GDEMenuBar.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Systems/RetroSystemAdder.h"
#include "Systems/RetroSystemLabels.h"
#include "Systems/RetroSystemTableService.h"
#include "UiTestSupport.h"
#include "Views/RetroAddSystemsDialog.h"
#include "Views/RetroEditorExtensions.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Opens the dialog the way the command does and returns it.
RetroAddSystemsDialog& OpenDialog(UiFixture& f)
{
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    extensions.AddSystems();
    f.Settle();
    REQUIRE(extensions.Dialog() != nullptr);
    return *extensions.Dialog();
}

// True when the project tree's context menu for the item at `path` holds the Add Systems command.
bool ContextMenuHasAddSystems(UiFixture& f, std::string_view path)
{
    auto* item = dynamic_cast<GDItem*>(GDEObjectPathResolver::Resolve(*f.document, path));
    REQUIRE(item != nullptr);
    f.editor->Selection().Set({item});
    f.Settle();
    GDEProjectTree* tree = f.editor->ProjectTree();
    REQUIRE(tree != nullptr);
    GDEMenuModel menu;
    tree->BuildMenu("ProjectTreeContext", menu);
    return menu.IndexOfCommand(std::string(RetroEditorExtensions::AddSystemsCommandId)) >= 0;
}

} // namespace

TEST_CASE("The Collection menu holds Add Systems, and so does the context menu of the Systems container only")
{
    UiFixture f;
    CHECK_FALSE(ContextMenuHasAddSystems(f, "Games/Systems"));
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);

    CHECK(f.editor->MenuBar().FindMenu("Collection") >= 0);
    CHECK(f.editor->MenuBar().FindMenu("Retro") < 0);
    GDEMenuModel model;
    extensions.BuildMenu("Collection", model);
    CHECK(model.IndexOfCommand(std::string(RetroEditorExtensions::AddSystemsCommandId)) == 0);

    CHECK(ContextMenuHasAddSystems(f, "Games/Systems"));
    CHECK_FALSE(ContextMenuHasAddSystems(f, "Games/Systems/snes"));
    CHECK_FALSE(ContextMenuHasAddSystems(f, "Games"));
    RetroEditorExtensions::Uninstall();
}

TEST_CASE("The dialog lists the missing systems, filters them and keeps ticks while a search hides them")
{
    UiFixture f;
    GDItem* container = RetroSystemAdder::FindContainer(*f.document);
    REQUIRE(container != nullptr);
    const std::vector<const RetroSystemInfo*> missing = RetroSystemAdder::MissingSystems(RetroSystemTableService::Table(), *container);
    // The small project has snes and nes already.
    CHECK(missing.size() + 2 == RetroSystemTableService::Table().Systems().size());

    RetroAddSystemsDialog& dialog = OpenDialog(f);
    CHECK(dialog.SystemCount() == missing.size());
    CHECK(dialog.CheckBoxFor("snes") == nullptr);
    CHECK(dialog.CheckBoxFor("nes") == nullptr);
    REQUIRE(dialog.CheckBoxFor("gba") != nullptr);
    CHECK(dialog.CheckBoxFor("gba")->Text() == RetroSystemLabels::Label(*RetroSystemTableService::Table().Find("gba")));
    CHECK_FALSE(dialog.OkButton()->IsEnabled());
    CHECK(dialog.SelectedCount() == 0);

    dialog.CheckBoxFor("gba")->SetChecked(true);
    CHECK(dialog.OkButton()->IsEnabled());
    CHECK(dialog.SelectedIds() == std::vector<std::string>{"gba"});

    // A search hides the others; the tick of a hidden system stays.
    dialog.SetSearchText("megadrive");
    CHECK(dialog.VisibleCount() >= 1);
    CHECK(dialog.VisibleCount() < dialog.SystemCount());
    CHECK_FALSE(dialog.CheckBoxFor("gba")->IsVisible());
    CHECK(dialog.SelectedIds() == std::vector<std::string>{"gba"});

    // Select All / Select None act on the shown systems only.
    dialog.SelectAllButton()->Click();
    CHECK(dialog.SelectedCount() == dialog.VisibleCount() + 1);
    dialog.SelectNoneButton()->Click();
    CHECK(dialog.SelectedIds() == std::vector<std::string>{"gba"});

    dialog.SetSearchText("");
    CHECK(dialog.VisibleCount() == dialog.SystemCount());
    dialog.Close(GDEDialogResult::Cancel);
    f.Settle();
}

TEST_CASE("The Add Systems command adds the ticked systems as one undo step")
{
    UiFixture f;
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);

    GDECommand* command = f.editor->Application().Commands().Find(RetroEditorExtensions::AddSystemsCommandId);
    REQUIRE(command != nullptr);
    CHECK(command->IsEnabled());
    CHECK(f.editor->MenuBar().FindMenu(RetroEditorExtensions::MenuName) >= 0);

    GDItem* container = RetroSystemAdder::FindContainer(*f.document);
    REQUIRE(container != nullptr);
    const std::size_t childrenBefore = container->Children().size();
    const std::size_t entriesBefore = f.editor->Stack().Count();

    command->Execute();
    f.Settle();
    REQUIRE(extensions.Dialog() != nullptr);
    CHECK_FALSE(command->IsEnabled()); // not twice at once
    RetroAddSystemsDialog& dialog = *extensions.Dialog();
    dialog.CheckBoxFor("gba")->SetChecked(true);
    dialog.CheckBoxFor("megadrive")->SetChecked(true);
    dialog.OkButton()->Click();
    f.Settle();

    CHECK(extensions.Dialog() == nullptr);
    CHECK(container->Children().size() == childrenBefore + 2);
    CHECK(f.editor->Stack().Count() == entriesBefore + 1);
    CHECK(f.Text("Games/Systems/gba", "System") == "gba");
    CHECK(f.Text("Games/Systems/megadrive", "IsIncluded") == "true");

    f.editor->Stack().Undo();
    f.Settle();
    CHECK(container->Children().size() == childrenBefore);
    f.editor->Stack().Redo();
    f.Settle();
    CHECK(container->Children().size() == childrenBefore + 2);
}

TEST_CASE("Cancelling the Add Systems dialog adds nothing")
{
    UiFixture f;
    RetroAddSystemsDialog& dialog = OpenDialog(f);
    const std::size_t entries = f.editor->Stack().Count();
    dialog.CheckBoxFor("gba")->SetChecked(true);
    dialog.Close(GDEDialogResult::Cancel);
    f.Settle();
    CHECK(f.editor->Stack().Count() == entries);
    CHECK(RetroEditorExtensions::Install(*f.editor).Dialog() == nullptr);
}

TEST_CASE("The command is disabled without a system table")
{
    UiFixture f(false);
    RetroEditorExtensions::Install(*f.editor);
    CHECK_FALSE(f.editor->Application().Commands().Find(RetroEditorExtensions::AddSystemsCommandId)->IsEnabled());
}

TEST_CASE("The command is disabled without a project")
{
    UiFixture f(true, false);
    RetroEditorExtensions::Install(*f.editor);
    CHECK_FALSE(f.editor->Application().Commands().Find(RetroEditorExtensions::AddSystemsCommandId)->IsEnabled());
}

TEST_CASE("The dialog says so when the project has every system")
{
    UiFixture f;
    GDItem* container = RetroSystemAdder::FindContainer(*f.document);
    REQUIRE(container != nullptr);
    std::vector<std::string> all;
    for (const RetroSystemInfo& info : RetroSystemTableService::Table().Systems())
        all.push_back(info.id);
    REQUIRE(RetroSystemAdder::Add(f.editor->Stack(), *container, RetroSystemTableService::Table(), all).has_value());

    RetroAddSystemsDialog& dialog = OpenDialog(f);
    CHECK(dialog.SystemCount() == 0);
    CHECK_FALSE(dialog.OkButton()->IsEnabled());
    dialog.Close(GDEDialogResult::Cancel);
    f.Settle();
    RetroEditorExtensions::Uninstall();
}

TEST_CASE("Screenshot of the Add Systems dialog for a visual check, when RETRO_UI_SCREENSHOT_DIR names a folder")
{
    const char* dir = std::getenv("RETRO_UI_SCREENSHOT_DIR");
    if (dir == nullptr || *dir == '\0')
        return;
    UiFixture f;
    RetroAddSystemsDialog& dialog = OpenDialog(f);
    dialog.CheckBoxFor("gba")->SetChecked(true);
    f.editor->Application().ProcessPending();
    CHECK(dialog.SaveScreenshot(std::filesystem::path(dir) / "AddSystems.bmp").has_value());
    dialog.Close(GDEDialogResult::Cancel);
    f.Settle();
    RetroEditorExtensions::Uninstall();
}
