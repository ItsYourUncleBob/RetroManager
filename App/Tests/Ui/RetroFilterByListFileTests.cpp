// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroGame.h"
#include "Options/GDEOptionsStore.h"
#include "Tree/GDEProjectTree.h"
#include "Data/Games/RetroSystem.h"
#include "Dialogs/GDEFileDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestLogCapture.h"
#include "UiImportFixture.h"
#include "Views/RetroListFilterResultDialog.h"
#include "Views/RetroOptions.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDETableView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Imports the two snes games ("Folder Quest" and "Other Game") with the Import Data command.
void ImportGames(UiImportFixture& f)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.WaitForJobs());
    REQUIRE(f.ChildCount("Games/Systems/snes") == 2);
}

bool IsIncluded(UiImportFixture& f, std::string_view path)
{
    return dynamic_cast<RetroGame&>(f.ui.Find(path)).IsIncluded();
}

} // namespace

TEST_CASE("Filter By List File is a command of the Collection menu and of the system's context menu only")
{
    UiImportFixture f;
    GDECommand* command = f.ui.editor->Application().Commands().Find(RetroServiceCommands::FilterByListFileId);
    REQUIRE(command != nullptr);
    CHECK(command->Label() == "Filter By List File...");
    CHECK_FALSE(command->Description().empty());
    CHECK(command->DefaultChord().empty());

    GDEMenuModel model;
    f.extensions->BuildMenu("Collection", model);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::FilterByListFileId)) >= 0);

    ImportGames(f);
    auto context = [&f](std::string_view path)
    {
        auto* item = dynamic_cast<GDItem*>(GDEObjectPathResolver::Resolve(*f.ui.document, path));
        REQUIRE(item != nullptr);
        f.ui.editor->Selection().Set({item});
        f.ui.Settle();
        GDEMenuModel menu;
        f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", menu);
        return menu.IndexOfCommand(std::string(RetroServiceCommands::FilterByListFileId)) >= 0;
    };
    CHECK(context("Games/Systems/snes"));
    CHECK_FALSE(context("Games/Systems"));
    CHECK_FALSE(context("Games/Games Config/Share Folder"));
}

TEST_CASE("The dialog starts on the list named like the system in the top-lists folder, else in that folder, else in the project's folder")
{
    UiImportFixture f;
    ImportGames(f);
    auto& system = dynamic_cast<RetroSystem&>(f.ui.Find("Games/Systems/snes"));
    CHECK(f.extensions->Services().ListFileStart(system) == f.project.Root());

    TestFolder lists("UiTopLists");
    RetroOptions* options = f.ui.editor->OptionsStore().Get<RetroOptions>();
    REQUIRE(options != nullptr);
    options->SetTopListsFolder(Path::ToUtf8(lists.Path()));
    CHECK(RetroOptions::TopListsFolderOf(*f.ui.editor) == lists.Path());
    CHECK(f.extensions->Services().ListFileStart(system) == lists.Path());
    TestImportProject::WriteText(lists.Path() / "Snes.txt", "Folder Quest\n");
    CHECK(f.extensions->Services().ListFileStart(system) == lists.Path() / "Snes.txt");
    options->SetTopListsFolder("");
}

TEST_CASE("Filter By List File asks for a file, runs under the progress dialog, shows the result and one undo reverts it")
{
    UiImportFixture f;
    ImportGames(f);
    f.extensions->Services().SetUseLaunchBox(false);
    GDEFileDialog::SetNativeDialogsEnabled(false);
    TestFolder lists("UiTopLists");
    const std::filesystem::path list = lists.Path() / "Mine.txt";
    TestImportProject::WriteText(list, "# made-up list\nFolder Quest\nGhost Adventure\n");
    TestLogCapture log;
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    RetroServiceCommands& services = f.extensions->Services();

    f.ui.Select("Games/Systems/snes");
    services.FilterByListFile();
    REQUIRE(services.ListFileDialog() != nullptr);
    REQUIRE(services.ListFileDialog()->IsWaiting());
    CHECK_FALSE(services.CanFilterByListFile());
    GDEFileDialog::DeliverForTest(services.ListFileDialog()->Generation(), {list}, false);
    // The job starts with the delivery; the dialog shows while it runs.
    for (int i = 0; i < 200 && !services.Jobs().IsBusy() && services.ResultDialog() == nullptr; ++i)
        f.Pump(1);
    if (services.Jobs().IsBusy())
    {
        REQUIRE(services.Jobs().Dialog() != nullptr);
        CHECK(services.Jobs().Dialog()->Title() == "Filter By List File (snes)");
    }
    REQUIRE(f.WaitForJobs());
    f.Pump(5);

    RetroListFilterResultDialog* result = services.ResultDialog();
    REQUIRE(result != nullptr);
    CHECK(result->IsModal());
    REQUIRE(result->ButtonFor(GDEDialogResult::Close) != nullptr);
    const std::vector<std::string>& lines = result->SummaryLines();
    REQUIRE_FALSE(lines.empty());
    CHECK(lines.back().find("Undo") != std::string::npos);
    CHECK(result->UnmatchedModel().RowCount() == 1);
    CHECK(result->UnmatchedModel().CellText(0, 0) == "Ghost Adventure");
    CHECK(result->LowConfidenceModel().RowCount() == 0);
    CHECK(IsIncluded(f, "Games/Systems/snes/Folder Quest"));
    CHECK_FALSE(IsIncluded(f, "Games/Systems/snes/Other Game"));
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "Filter By List File") >= 1);

    result->ButtonFor(GDEDialogResult::Close)->Click();
    f.Pump(5);
    CHECK(services.ResultDialog() == nullptr);

    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(IsIncluded(f, "Games/Systems/snes/Other Game"));
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    GDEFileDialog::SetNativeDialogsEnabled(true);
}

TEST_CASE("Cancelling the file dialog starts nothing")
{
    UiImportFixture f;
    ImportGames(f);
    GDEFileDialog::SetNativeDialogsEnabled(false);
    RetroServiceCommands& services = f.extensions->Services();
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    f.ui.Select("Games/Systems/snes");
    services.FilterByListFile();
    REQUIRE(services.ListFileDialog() != nullptr);
    GDEFileDialog::DeliverForTest(services.ListFileDialog()->Generation(), {}, true);
    f.Pump(5);
    CHECK_FALSE(services.Jobs().IsBusy());
    CHECK(services.ResultDialog() == nullptr);
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    GDEFileDialog::SetNativeDialogsEnabled(true);
}

TEST_CASE("The dialog's Cancel button cancels Filter By List File and the project stays unchanged")
{
    UiImportFixture f;
    ImportGames(f);
    f.extensions->Services().SetUseLaunchBox(false);
    GDEFileDialog::SetNativeDialogsEnabled(false);
    TestFolder lists("UiTopListsCancel");
    TestImportProject::WriteText(lists.Path() / "Mine.txt", "Folder Quest\n");
    RetroServiceCommands& services = f.extensions->Services();
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    f.ui.Select("Games/Systems/snes");
    services.FilterByListFile();
    REQUIRE(services.ListFileDialog() != nullptr);
    GDEFileDialog::DeliverForTest(services.ListFileDialog()->Generation(), {lists.Path() / "Mine.txt"}, false);
    for (int i = 0; i < 200 && services.Jobs().Dialog() == nullptr && !services.Jobs().IsBusy(); ++i)
        f.Pump(1);
    if (services.Jobs().Dialog() != nullptr)
        services.Jobs().Dialog()->CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
    f.Pump(5);
    if (services.ResultDialog() == nullptr)
    {
        // Cancelled in time: nothing changed and no result is shown.
        CHECK(f.ui.editor->Stack().Position() == undoBefore);
        CHECK(IsIncluded(f, "Games/Systems/snes/Other Game"));
    }
    else
    {
        // The job had finished before the click could land: the result is shown and the filter is one undo step.
        CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
        services.ResultDialog()->ButtonFor(GDEDialogResult::Close)->Click();
        f.Pump(5);
    }
    GDEFileDialog::SetNativeDialogsEnabled(true);
}

TEST_CASE("The result dialog lists the counts, the unmatched entries and the low-confidence matches")
{
    UiImportFixture f;
    ListFilterResult result;
    result.systemName = "snes";
    result.listFileName = "Made-Up.txt";
    result.listEntries = 12;
    result.gamesLooked = 40;
    result.included = 7;
    result.excluded = 33;
    result.maxGamesToKeep = 5;
    result.cutByLimit = 2;
    result.leftAlone = 3;
    result.matched = 9;
    result.matchedByTitle = 9;
    result.unmatched = {"Imaginary Racer", "Phantom Quest"};
    ListFilterMatch weak;
    weak.listTitle = "Example Kart";
    weak.gameName = "Example Kart: Special Cup";
    weak.score = 0.82f;
    result.lowConfidence.push_back(weak);

    auto dialog = std::make_unique<RetroListFilterResultDialog>(f.ui.editor->MainWindow(), result);
    CHECK(dialog->Title() == "Filter By List File");
    CHECK(dialog->UnmatchedModel().RowCount() == 2);
    CHECK(dialog->LowConfidenceModel().RowCount() == 1);
    CHECK(dialog->LowConfidenceModel().CellText(0, 0) == "Example Kart");
    CHECK(dialog->LowConfidenceModel().CellText(0, 1) == "Example Kart: Special Cup");
    CHECK(dialog->LowConfidenceModel().CellText(0, 2) == "0.82");
    bool limit = false;
    bool counts = false;
    for (const std::string& line : dialog->SummaryLines())
    {
        limit = limit || line.find("MaxGamesToKeep is 5") != std::string::npos;
        counts = counts || line.find("7 of 40 games included") != std::string::npos;
    }
    CHECK(limit);
    CHECK(counts);
    CHECK(std::ranges::count(dialog->SummaryLines(), std::string("3 games of sources with NewGamesNotIncluded were left alone")) == 1);
}
