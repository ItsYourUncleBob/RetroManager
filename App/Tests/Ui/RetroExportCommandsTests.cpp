// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Games/RetroFolderSource.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Export/ExportManifest.h"
#include "GDRegistry.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "UiImportFixture.h"
#include "Views/RetroDestinationPickerDialog.h"
#include "Views/RetroExportCommands.h"
#include "Views/RetroExportPlanDialog.h"
#include "Views/RetroServiceCommands.h"
#include "Views/Jobs/RetroRunnerJob.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETableView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr std::chrono::seconds Timeout{60};

Destination* AddDestination(UiImportFixture& f, const std::string& name, bool createFolder = true)
{
    GDItem* destinations = nullptr;
    for (const auto& child : f.ui.document->Root()->Children())
    {
        if (dynamic_cast<Destinations*>(child.get()) != nullptr)
            destinations = child.get();
    }
    REQUIRE(destinations != nullptr);
    auto destination = GDRegistry::Instance().Create<Destination>(CreateMode::New);
    destination->SetName(name);
    const fs::path root = f.project.Root() / ("dest_" + name);
    if (createFolder)
        fs::create_directories(root);
    destination->SetRootPath(root.generic_string());
    Destination* raw = destination.get();
    REQUIRE(destinations->AddChild(std::move(destination)).has_value());
    f.ui.Settle();
    return raw;
}

fs::path RootOf(const Destination& destination)
{
    return fs::path(destination.RootPath());
}

void ImportGames(UiImportFixture& f)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs());
}

// Runs the loop until the plan dialog of the export is open.
bool WaitForPlanDialog(UiImportFixture& f)
{
    const auto end = std::chrono::steady_clock::now() + Timeout;
    while (f.extensions->Export().PlanDialog() == nullptr)
    {
        if (std::chrono::steady_clock::now() > end || (!f.extensions->Export().IsBusy()))
            return false;
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    f.ui.Settle();
    return true;
}

// Runs the loop until `count` exports have run to their end and the command is idle again.
bool WaitForRuns(UiImportFixture& f, std::size_t count)
{
    const auto end = std::chrono::steady_clock::now() + Timeout;
    while (f.extensions->Export().RunCount() < count || f.extensions->Export().IsBusy() || !f.ui.editor->Application().Jobs().IsIdle())
    {
        if (std::chrono::steady_clock::now() > end)
            return false;
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    f.ui.Settle();
    f.ui.Settle();
    return true;
}

bool WaitForIdle(UiImportFixture& f)
{
    const auto end = std::chrono::steady_clock::now() + Timeout;
    while (f.extensions->Export().IsBusy() || !f.ui.editor->Application().Jobs().IsIdle())
    {
        if (std::chrono::steady_clock::now() > end)
            return false;
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    f.ui.Settle();
    return true;
}

void SelectDestination(UiImportFixture& f, Destination& destination)
{
    f.ui.editor->Selection().Set({&destination});
    f.ui.Settle();
}

// Starts an export command on the selected destination and waits for its plan dialog.
RetroExportPlanDialog& PlanOf(UiImportFixture& f, ExportMode mode)
{
    f.extensions->Export().Run(mode);
    REQUIRE(WaitForPlanDialog(f));
    RetroExportPlanDialog* dialog = f.extensions->Export().PlanDialog();
    REQUIRE(dialog != nullptr);
    return *dialog;
}

// Presses Export in the plan dialog and waits for the export to end.
void PressExport(UiImportFixture& f, RetroExportPlanDialog& dialog, std::size_t runsAfter)
{
    REQUIRE(dialog.ExportButton() != nullptr);
    dialog.ExportButton()->Click();
    REQUIRE(WaitForRuns(f, runsAfter));
}

std::string ReadText(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return "<missing>";
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::size_t CountFiles(const fs::path& root)
{
    std::size_t count = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->is_regular_file())
            ++count;
    }
    return count;
}

bool HasPartFiles(const fs::path& root)
{
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().filename().string().find(".part-") != std::string::npos)
            return true;
    }
    return false;
}

const GDEMenuItem* FindSubmenu(const GDEMenuModel& model, std::string_view title)
{
    for (const GDEMenuItem& item : model.Items())
    {
        if (item.kind == GDEMenuItem::Kind::Submenu && item.label == title)
            return &item;
    }
    return nullptr;
}

bool HasLine(const std::vector<std::string>& lines, const std::string& part)
{
    for (const std::string& line : lines)
    {
        if (line.find(part) != std::string::npos)
            return true;
    }
    return false;
}

// BIOS: the "Share Folder" source also supplies BIOS files; the list names a file for snes by the system's id.
void AddBios(UiImportFixture& f)
{
    dynamic_cast<RetroFolderSource&>(f.ui.Find("Games/Games Config/Share Folder")).SetUseForBios(true);
    const fs::path share = f.project.FilesRoot() / "share";
    TestImportProject::WriteFile(share / "bios/readme.txt", "snes:\n bios/example_ui.bin\n");
    TestImportProject::WriteFile(share / "bios/example_ui.bin", "made-up bios content");
}

std::string LastExportOf(UiImportFixture& f, const std::string& name)
{
    return f.ui.Text("Destinations/" + name, "LastExport");
}

} // namespace

TEST_CASE("The export commands are registered without chords, in the Export submenu of the Collection menu and in a Destination's context menu")
{
    UiImportFixture f;
    const std::pair<std::string_view, const char*> expected[] = {{RetroExportCommands::ExportDataId, "Export Data"},
                                                                {RetroExportCommands::ExportNewDataId, "Export New Data"},
                                                                {RetroExportCommands::ExportMetadataOnlyId, "Export Metadata Only"},
                                                                {RetroExportCommands::ExportGamelistsId, "Export Gamelists"}};
    for (const auto& [id, label] : expected)
    {
        GDECommand* command = f.ui.editor->Application().Commands().Find(id);
        REQUIRE_MESSAGE(command != nullptr, "no command " << id);
        CHECK(command->Label() == label);
        CHECK(command->DefaultChord().empty());
        CHECK_FALSE(command->Description().empty());
    }
    GDEMenuModel model;
    f.extensions->BuildMenu("Collection", model);
    const GDEMenuItem* submenu = FindSubmenu(model, RetroExportCommands::MenuTitle);
    REQUIRE(submenu != nullptr);
    std::vector<std::string> ids;
    for (const GDEMenuItem& item : submenu->children)
        ids.push_back(item.commandId);
    CHECK(ids == std::vector<std::string>{"Retro.ExportData", "Retro.ExportNewData", "Retro.ExportMetadataOnly", "Retro.ExportGamelists"});

    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    GDEMenuModel context;
    f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", context);
    std::vector<std::string> contextIds;
    for (const GDEMenuItem& item : context.Items())
        contextIds.push_back(item.commandId);
    for (const auto& [id, label] : expected)
        CHECK(HasLine(contextIds, std::string(id)));
}

TEST_CASE("The export commands are disabled without a project, without a destination and while a job runs")
{
    {
        UiFixture none(true, false);
        RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*none.editor);
        for (const std::string_view id : {RetroExportCommands::ExportDataId, RetroExportCommands::ExportNewDataId, RetroExportCommands::ExportMetadataOnlyId,
                                          RetroExportCommands::ExportGamelistsId})
            CHECK_FALSE(none.editor->Application().Commands().Find(id)->IsEnabled());
        CHECK_FALSE(extensions.Export().IsBusy());
    }
    UiImportFixture f;
    GDECommandRegistry& commands = f.ui.editor->Application().Commands();
    // a project without a Destination
    CHECK_FALSE(commands.Find(RetroExportCommands::ExportDataId)->IsEnabled());
    AddDestination(f, "Staging");
    for (const std::string_view id : {RetroExportCommands::ExportDataId, RetroExportCommands::ExportNewDataId, RetroExportCommands::ExportMetadataOnlyId,
                                      RetroExportCommands::ExportGamelistsId})
        CHECK(commands.Find(id)->IsEnabled());
    // a running job disables them
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    for (const std::string_view id : {RetroExportCommands::ExportDataId, RetroExportCommands::ExportNewDataId, RetroExportCommands::ExportMetadataOnlyId,
                                      RetroExportCommands::ExportGamelistsId})
        CHECK_FALSE(commands.Find(id)->IsEnabled());
    f.extensions->Export().ExportData();
    CHECK_FALSE(f.extensions->Export().IsBusy());
    REQUIRE(f.WaitForJobs());
    CHECK(commands.Find(RetroExportCommands::ExportDataId)->IsEnabled());
}

TEST_CASE("Export Data: plan dialog with the expected numbers, Export copies the files, LastExport is set in one undo step, the Output panel has the summary")
{
    UiImportFixture f;
    AddBios(f);
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    TestLogCapture log;
    const std::size_t undoBefore = f.ui.editor->Stack().Position();

    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    CHECK(dialog.Title() == "Export Data to 'Staging'");
    CHECK(dialog.IsModal());
    const ExportPlanReport& report = dialog.Report();
    CHECK(HasLine(report.lines, "Destination: Staging"));
    CHECK(HasLine(report.lines, "ROMs and ROM sets: add 2 ("));
    CHECK(HasLine(report.lines, "BIOS files: add 1 ("));
    CHECK(HasLine(report.lines, "Game lists: write 1"));
    CHECK(HasLine(report.lines, "free at the destination"));
    CHECK_FALSE(report.nothingToDo);
    CHECK_FALSE(report.removesFiles);
    CHECK_FALSE(report.CancelIsDefault());
    REQUIRE(dialog.ExportButton() != nullptr);
    REQUIRE(dialog.CancelButton() != nullptr);
    CHECK(dialog.CloseButton() == nullptr);
    CHECK(dialog.DefaultButton() == dialog.ExportButton());
    // the dialog wrote nothing
    CHECK(CountFiles(RootOf(*destination)) == 0);
    CHECK(f.extensions->Export().IsBusy());

    PressExport(f, dialog, 1);
    CHECK(ReadText(RootOf(*destination) / "roms/snes/Folder Quest.sfc") == "made-up content");
    CHECK(ReadText(RootOf(*destination) / "roms/snes/Other Game.sfc") == "made-up content");
    CHECK(ReadText(RootOf(*destination) / "bios/example_ui.bin") == "made-up bios content");
    CHECK(ReadText(RootOf(*destination) / "roms/snes/gamelist.xml").find("<name>Folder Quest</name>") != std::string::npos);
    CHECK(fs::exists(RootOf(*destination) / ".retromanager/Manifest.json"));
    const ExportRunResult& result = f.extensions->Export().LastResult();
    CHECK_FALSE(result.failed);
    CHECK_FALSE(result.cancelled);
    CHECK(result.added == 3);
    CHECK(result.gameListsWritten == 1);

    // LastExport, set through the command stack: one undo step
    const std::string lastExport = LastExportOf(f, "Staging");
    CHECK(lastExport.find("Export Data: copied 3 file(s)") != std::string::npos);
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(LastExportOf(f, "Staging").empty());
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    f.ui.editor->Stack().Redo();
    CHECK(LastExportOf(f, "Staging") == lastExport);

    // the Output panel
    CHECK(log.Count(LogLevel::Info, "Export Data to 'Staging': plan: add 3 file(s)") == 1);
    CHECK(log.Count(LogLevel::Info, "Export Data to 'Staging': copied 3 file(s)") == 1);
}

TEST_CASE("Export New Data finds nothing to do the second time: the plan dialog says so and offers only Close")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    PressExport(f, PlanOf(f, ExportMode::ChangesOnly), 1);
    CHECK(LastExportOf(f, "Staging").find("Export New Data: copied 2 file(s)") != std::string::npos);

    RetroExportPlanDialog& again = PlanOf(f, ExportMode::ChangesOnly);
    CHECK(again.Report().nothingToDo);
    CHECK(HasLine(again.Report().lines, "Nothing to do"));
    CHECK(again.ExportButton() == nullptr);
    CHECK(again.CancelButton() == nullptr);
    REQUIRE(again.CloseButton() != nullptr);
    again.CloseButton()->Click();
    REQUIRE(WaitForIdle(f));
    CHECK(f.extensions->Export().RunCount() == 1);
}

TEST_CASE("Cancel in the plan dialog writes nothing")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    TestLogCapture log;
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    dialog.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
    CHECK(CountFiles(RootOf(*destination)) == 0);
    CHECK(f.extensions->Export().RunCount() == 0);
    CHECK(LastExportOf(f, "Staging").empty());
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    CHECK(log.Count(LogLevel::Info, "cancelled; nothing was written") == 1);
    // Escape is Cancel as well
    RetroExportPlanDialog& second = PlanOf(f, ExportMode::Everything);
    second.RequestCancel();
    REQUIRE(WaitForIdle(f));
    CHECK(CountFiles(RootOf(*destination)) == 0);
}

TEST_CASE("The plan dialog makes Cancel the default when the plan removes files")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    PressExport(f, PlanOf(f, ExportMode::Everything), 1);
    // a game that is no longer included: its files are no longer wanted
    REQUIRE(f.ui.Find("Games/Systems/snes/Other Game").SetProperty("IsIncluded", Value::From(false)).has_value());
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    CHECK(dialog.Report().removesFiles);
    CHECK(HasLine(dialog.Report().lines, "1 file(s) written by an earlier export are no longer wanted and will be removed"));
    CHECK(dialog.Report().CancelIsDefault());
    CHECK(dialog.DefaultButton() == dialog.CancelButton());
    dialog.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
    CHECK(fs::exists(RootOf(*destination) / "roms/snes/Other Game.sfc"));
    // Export removes it
    PressExport(f, PlanOf(f, ExportMode::Everything), 2);
    CHECK_FALSE(fs::exists(RootOf(*destination) / "roms/snes/Other Game.sfc"));
    CHECK(fs::exists(RootOf(*destination) / "roms/snes/Folder Quest.sfc"));
}

namespace
{

// The row of the dialog's table with this action, game and path (-1 when there is none).
int FindItemRow(const RetroExportPlanDialog& dialog, const std::string& action, const std::string& game, const std::string& path)
{
    const RetroExportPlanTableModel& model = dialog.ItemsModel();
    for (int row = 0; row < model.RowCount(); ++row)
    {
        if (model.CellText(row, RetroExportPlanTableModel::ActionColumn) == action && model.CellText(row, RetroExportPlanTableModel::GameColumn) == game &&
            model.CellText(row, RetroExportPlanTableModel::PathColumn) == path)
            return row;
    }
    return -1;
}

int CountItemRows(const RetroExportPlanDialog& dialog, const std::string& action)
{
    int count = 0;
    for (int row = 0; row < dialog.ItemsModel().RowCount(); ++row)
        count += dialog.ItemsModel().CellText(row, RetroExportPlanTableModel::ActionColumn) == action ? 1 : 0;
    return count;
}

// Exports everything, excludes "Other Game", and opens the plan of `mode`.
RetroExportPlanDialog& PlanWithOneGameLeftOut(UiImportFixture& f, Destination& destination, ExportMode mode)
{
    SelectDestination(f, destination);
    PressExport(f, PlanOf(f, ExportMode::Everything), 1);
    REQUIRE(f.ui.Find("Games/Systems/snes/Other Game").SetProperty("IsIncluded", Value::From(false)).has_value());
    return PlanOf(f, mode);
}

} // namespace

TEST_CASE("Export New Data after a game was left out: the dialog lists the game's file as a Remove row, counts no problem, and the Output panel names what was deleted")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    TestLogCapture log;
    RetroExportPlanDialog& dialog = PlanWithOneGameLeftOut(f, *destination, ExportMode::ChangesOnly);
    const ExportPlanReport& report = dialog.Report();
    CHECK(report.removeCount == 1);
    CHECK(report.ProblemCount() == 0);
    CHECK(HasLine(report.lines, "1 file(s) written by an earlier export are no longer wanted and will be removed"));
    CHECK(dialog.ProblemsLabel()->Text().starts_with("No problems"));
    const int row = FindItemRow(dialog, "Remove", "Other Game", "roms/snes/Other Game.sfc");
    REQUIRE(row >= 0);
    CHECK(dialog.ItemsModel().CellText(row, RetroExportPlanTableModel::SystemColumn) == "snes");
    CHECK(dialog.ItemsModel().CellText(row, RetroExportPlanTableModel::KindColumn) == "ROM");
    CHECK(CountItemRows(dialog, "Remove") == 1);
    CHECK(CountItemRows(dialog, "Problem") == 0);
    CHECK(CountItemRows(dialog, "Conflict") == 0);
    // no BIOS source in this project: nothing is said about BIOS files except at most notes, which are rows of their own
    CHECK(CountItemRows(dialog, "Note") == static_cast<int>(report.noteCount));
    CHECK(dialog.DefaultButton() == dialog.CancelButton());

    PressExport(f, dialog, 2);
    CHECK_FALSE(fs::exists(RootOf(*destination) / "roms/snes/Other Game.sfc"));
    CHECK(f.extensions->Export().LastResult().removedFiles.size() == 1);
    CHECK(log.Count(LogLevel::Info, "removed: roms/snes/Other Game.sfc (snes, Other Game)") == 1);
}

TEST_CASE("Export Data after a game was left out lists the same Remove row")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    TestLogCapture log;
    RetroExportPlanDialog& dialog = PlanWithOneGameLeftOut(f, *destination, ExportMode::Everything);
    CHECK(FindItemRow(dialog, "Remove", "Other Game", "roms/snes/Other Game.sfc") >= 0);
    CHECK(dialog.Report().ProblemCount() == 0);
    PressExport(f, dialog, 2);
    CHECK_FALSE(fs::exists(RootOf(*destination) / "roms/snes/Other Game.sfc"));
    CHECK(log.Count(LogLevel::Info, "removed: roms/snes/Other Game.sfc (snes, Other Game)") == 1);
}

TEST_CASE("The plan dialog of every command lists its items: Export Gamelists lists the game lists to write, Export Data the ROMs and the game list")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    RetroExportPlanDialog& lists = PlanOf(f, ExportMode::GamelistsOnly);
    CHECK(CountItemRows(lists, "Add") == 1);
    const RetroExportPlanTableModel& model = lists.ItemsModel();
    int found = -1;
    for (int row = 0; row < model.RowCount(); ++row)
    {
        if (model.CellText(row, RetroExportPlanTableModel::KindColumn) == "game list")
            found = row;
    }
    REQUIRE(found >= 0);
    CHECK(model.CellText(found, RetroExportPlanTableModel::PathColumn) == "roms/snes/gamelist.xml");
    CHECK(model.CellText(found, RetroExportPlanTableModel::SystemColumn) == "snes");
    CHECK(model.CellText(found, RetroExportPlanTableModel::DetailColumn).find("entries: 2 added") != std::string::npos);
    lists.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
    RetroExportPlanDialog& data = PlanOf(f, ExportMode::Everything);
    CHECK(CountItemRows(data, "Add") == 3);
    CHECK(FindItemRow(data, "Add", "Folder Quest", "roms/snes/Folder Quest.sfc") >= 0);
    // a header click sorts the rows
    data.ItemsTable()->SortBy(RetroExportPlanTableModel::PathColumn, false);
    CHECK(data.ItemsModel().CellText(0, RetroExportPlanTableModel::PathColumn) == "roms/snes/gamelist.xml");
    data.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
}

TEST_CASE("More removals than the limit: the dialog lists the first ones, says how many are not listed, and the Output panel has all of them")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    PressExport(f, PlanOf(f, ExportMode::Everything), 1);
    REQUIRE(f.ui.Find("Games/Systems/snes/Other Game").SetProperty("IsIncluded", Value::From(false)).has_value());
    REQUIRE(f.ui.Find("Games/Systems/snes/Folder Quest").SetProperty("IsIncluded", Value::From(false)).has_value());
    f.extensions->Export().SetChangeLimit(1);
    TestLogCapture log;
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    CHECK(dialog.Report().removeCount == 2);
    CHECK(CountItemRows(dialog, "Remove") == 1);
    REQUIRE(dialog.HiddenLabel() != nullptr);
    CHECK(dialog.HiddenLabel()->Text().starts_with("and 2 more removals"));
    CHECK(log.Count(LogLevel::Info, "the plan dialog does not list") == 1);
    CHECK(log.Count(LogLevel::Info, "Remove: roms/snes/Other Game.sfc") == 1);
    dialog.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
}

TEST_CASE("A plan with few changes has no line about hidden rows")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    CHECK(dialog.HiddenLabel() == nullptr);
    CHECK(CountItemRows(dialog, "Add") == 3);
    dialog.CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
}

TEST_CASE("With two destinations and none selected a picker asks which; OK goes on, Cancel stops")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* first = AddDestination(f, "First");
    Destination* second = AddDestination(f, "Second");
    f.ui.editor->Selection().Clear();
    f.extensions->Export().ExportData();
    RetroDestinationPickerDialog* picker = f.extensions->Export().PickerDialog();
    REQUIRE(picker != nullptr);
    CHECK(picker->Model().RowCount() == 2);
    CHECK(picker->Model().RowText(0).starts_with("First"));
    CHECK(picker->OkButton()->IsEnabled());
    picker->Close(GDEDialogResult::Cancel);
    REQUIRE(WaitForIdle(f));
    CHECK(f.extensions->Export().PlanDialog() == nullptr);

    f.extensions->Export().ExportData();
    picker = f.extensions->Export().PickerDialog();
    REQUIRE(picker != nullptr);
    picker->SelectRow(1);
    CHECK(picker->Selected() == second->Id());
    picker->OkButton()->Click();
    REQUIRE(WaitForPlanDialog(f));
    RetroExportPlanDialog& dialog = *f.extensions->Export().PlanDialog();
    CHECK(HasLine(dialog.Report().lines, "Destination: Second"));
    PressExport(f, dialog, 1);
    CHECK(fs::exists(RootOf(*second) / "roms/snes/Folder Quest.sfc"));
    CHECK(CountFiles(RootOf(*first)) == 0);
    CHECK(LastExportOf(f, "Second").find("Export Data") != std::string::npos);
    CHECK(LastExportOf(f, "First").empty());

    // a selected destination is used without asking, the selected one of several
    SelectDestination(f, *first);
    f.extensions->Export().ExportData();
    CHECK(f.extensions->Export().PickerDialog() == nullptr);
    REQUIRE(WaitForPlanDialog(f));
    f.extensions->Export().PlanDialog()->CancelButton()->Click();
    REQUIRE(WaitForIdle(f));
}

TEST_CASE("A destination that cannot be used gives a message and starts nothing")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    TestLogCapture log;
    const fs::path missing = f.project.Root() / "no_such_folder";
    const fs::path aFile = f.project.Root() / "just_a_file.txt";
    TestImportProject::WriteFile(aFile, "x");

    struct Case
    {
        std::string root;
        const char* expected;
    };
    const Case cases[] = {{"", "has no folder set"},
                          {missing.generic_string(), "does not exist"},
                          {aFile.generic_string(), "is not a folder"},
                          {f.project.Root().generic_string(), "is the project folder"},
                          {(f.project.FilesRoot() / "share").generic_string(), "write into a source"},
                          {(f.project.FilesRoot() / "share" / "roms").generic_string(), "write into a source"},
                          {f.project.FilesRoot().generic_string(), "contains the source"}};
    for (const Case& test : cases)
    {
        CAPTURE(test.root);
        destination->SetRootPath(test.root);
        f.extensions->Export().ExportData();
        GDEMessageDialog* message = f.extensions->Export().MessageDialog();
        REQUIRE(message != nullptr);
        CHECK(message->Message().find(test.expected) != std::string::npos);
        CHECK(message->Message().find("Staging") != std::string::npos);
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        CHECK(f.extensions->Export().PlanDialog() == nullptr);
        message->Close(GDEDialogResult::Close);
        REQUIRE(WaitForIdle(f));
    }
    // never created
    CHECK_FALSE(fs::exists(missing));
    CHECK(log.Count(LogLevel::Error, "Export Data: ") == 7);
    CHECK(f.extensions->Export().RunCount() == 0);
    // the folder source and the project are untouched
    CHECK_FALSE(fs::exists(f.project.FilesRoot() / "share" / ".retromanager"));
}

TEST_CASE("Cancel on the progress dialog of a run before it starts leaves nothing; cancelling while it runs leaves no partial file; LastExport says cancelled")
{
    UiImportFixture f;
    // more and larger files so that the run takes a moment
    for (int i = 0; i < 40; ++i)
        TestImportProject::WriteFile(f.project.FilesRoot() / "share" / "roms" / "snes" / ("Big " + std::to_string(i) + ".sfc"), std::string(512 * 1024, static_cast<char>('a' + i % 26)));
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);

    // before the job's first step
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    dialog.ExportButton()->Click();
    GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
    REQUIRE(progress != nullptr);
    progress->RequestCancel();
    REQUIRE(WaitForRuns(f, 1));
    CHECK(f.extensions->Export().LastResult().cancelled);
    CHECK(CountFiles(RootOf(*destination)) == 0);
    CHECK(LastExportOf(f, "Staging").find("cancelled") != std::string::npos);

    // while it copies: wait for the first progress, then cancel
    RetroExportPlanDialog& again = PlanOf(f, ExportMode::Everything);
    again.ExportButton()->Click();
    progress = f.extensions->Services().Jobs().Dialog();
    REQUIRE(progress != nullptr);
    const auto end = std::chrono::steady_clock::now() + Timeout;
    while (f.extensions->Services().Jobs().Job() != nullptr && f.extensions->Services().Jobs().Job()->Label().find("Copying file") == std::string::npos &&
           std::chrono::steady_clock::now() < end)
    {
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (f.extensions->Services().Jobs().Dialog() != nullptr)
        f.extensions->Services().Jobs().Dialog()->RequestCancel();
    REQUIRE(WaitForRuns(f, 2));
    CHECK_FALSE(HasPartFiles(RootOf(*destination)));
    const ExportRunResult& result = f.extensions->Export().LastResult();
    // whatever was copied before the cancel is in the manifest, and nothing is half written
    const auto manifest = ExportManifest::Load(RootOf(*destination));
    REQUIRE(manifest.has_value());
    CHECK(manifest->Files().size() == CountFiles(RootOf(*destination)) - (fs::exists(RootOf(*destination) / ".retromanager/Manifest.json") ? 1 : 0));
    if (result.cancelled)
        CHECK(LastExportOf(f, "Staging").find("cancelled") != std::string::npos);
}

TEST_CASE("Cancel on the progress dialog of the plan ends the flow and writes nothing")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    TestLogCapture log;
    f.extensions->Export().ExportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
    REQUIRE(progress != nullptr);
    CHECK(progress->Title() == "Export Data (Staging): plan");
    progress->RequestCancel();
    REQUIRE(WaitForIdle(f));
    CHECK(f.extensions->Export().PlanDialog() == nullptr);
    CHECK(CountFiles(RootOf(*destination)) == 0);
    CHECK(log.Count(LogLevel::Info, "cancelled; nothing was written") == 1);
    // the command can be started again
    CHECK(f.extensions->Export().CanRun(ExportMode::Everything));
}

TEST_CASE("Export Gamelists and Export Metadata Only write only what their mode says")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    SelectDestination(f, *destination);
    RetroExportPlanDialog& lists = PlanOf(f, ExportMode::GamelistsOnly);
    CHECK(lists.Title() == "Export Gamelists to 'Staging'");
    CHECK_FALSE(HasLine(lists.Report().lines, "ROMs and ROM sets"));
    PressExport(f, lists, 1);
    CHECK(fs::exists(RootOf(*destination) / "roms/snes/gamelist.xml"));
    CHECK_FALSE(fs::exists(RootOf(*destination) / "roms/snes/Folder Quest.sfc"));
    CHECK(LastExportOf(f, "Staging").find("Export Gamelists") != std::string::npos);

    // metadata only: no media in this project, the lists are already there: nothing to do
    RetroExportPlanDialog& metadata = PlanOf(f, ExportMode::MetadataOnly);
    CHECK(metadata.Title() == "Export Metadata Only to 'Staging'");
    CHECK_FALSE(HasLine(metadata.Report().lines, "ROMs and ROM sets"));
    CHECK(metadata.Report().nothingToDo);
    REQUIRE(metadata.CloseButton() != nullptr);
    metadata.CloseButton()->Click();
    REQUIRE(WaitForIdle(f));
    CHECK_FALSE(fs::exists(RootOf(*destination) / "roms/snes/Folder Quest.sfc"));
}

TEST_CASE("The plan dialog lists problems, and conflicts make Cancel the default")
{
    UiImportFixture f;
    ImportGames(f);
    Destination* destination = AddDestination(f, "Staging");
    // a file of the device that is in the way of a ROM
    TestImportProject::WriteFile(RootOf(*destination) / "roms/snes/Folder Quest.sfc", "the device's own file");
    SelectDestination(f, *destination);
    RetroExportPlanDialog& dialog = PlanOf(f, ExportMode::Everything);
    CHECK(dialog.Report().hasSeriousProblems);
    CHECK(dialog.Report().CancelIsDefault());
    REQUIRE(dialog.ItemsModel().RowCount() >= 1);
    bool found = false;
    for (int row = 0; row < dialog.ItemsModel().RowCount(); ++row)
        found = found || dialog.ItemsModel().CellText(row, 0) == "Conflict";
    CHECK(found);
    CHECK(dialog.ItemsTable() != nullptr);
    PressExport(f, dialog, 1);
    CHECK(ReadText(RootOf(*destination) / "roms/snes/Folder Quest.sfc") == "the device's own file");
    CHECK(ReadText(RootOf(*destination) / "roms/snes/Other Game.sfc") == "made-up content");
}
