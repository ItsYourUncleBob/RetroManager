// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Data/Games/GamesConfig.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestDatFiles.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "UiImportFixture.h"
#include "Views/Jobs/RetroRunnerJob.h"
#include "Views/RetroServiceCommands.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Foundation/GDEInput.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEProgressBar.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr std::string_view AllIds[] = {RetroServiceCommands::ImportDataId, RetroServiceCommands::ImportNewGamesId, RetroServiceCommands::PruneMissingGamesId,
                                       RetroServiceCommands::UpdateMetadataId, RetroServiceCommands::ImportGameIdsId, RetroServiceCommands::HashGamesId,
                                       RetroServiceCommands::IdentifyGamesId, RetroServiceCommands::FilterByListFileId};

// The commands offered by the context menu of the item at `path`.
std::vector<std::string> ContextCommands(UiImportFixture& f, std::string_view path)
{
    auto* item = dynamic_cast<GDItem*>(GDEObjectPathResolver::Resolve(*f.ui.document, path));
    REQUIRE_MESSAGE(item != nullptr, "no item " << path);
    f.ui.editor->Selection().Set({item});
    f.ui.Settle();
    GDEMenuModel menu;
    f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", menu);
    std::vector<std::string> ids;
    for (const GDEMenuItem& entry : menu.Items())
    {
        if (entry.kind == GDEMenuItem::Kind::Command)
            ids.push_back(entry.commandId);
    }
    return ids;
}

bool Has(const std::vector<std::string>& ids, std::string_view id)
{
    for (const std::string& candidate : ids)
    {
        if (candidate == id)
            return true;
    }
    return false;
}

// Starts Import Data through the command and waits for the job.
void RunImport(UiImportFixture& f)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.WaitForJobs());
}

// Queues a chord for the main window (delivered by the next turn of the loop).
void QueueChord(UiImportFixture& f, GDEKey key, GDEModifiers modifiers)
{
    GDEKeyEvent down;
    down.key = key;
    down.modifiers = modifiers;
    f.ui.editor->Application().InjectEvent(f.ui.editor->MainWindow(), down);
    GDEKeyEvent up = down;
    up.type = GDEEventType::KeyUp;
    f.ui.editor->Application().InjectEvent(f.ui.editor->MainWindow(), up);
}

} // namespace

TEST_CASE("The service commands exist with their labels and no default shortcut")
{
    UiImportFixture f;
    GDECommandRegistry& commands = f.ui.editor->Application().Commands();
    const std::pair<std::string_view, const char*> expected[] = {{RetroServiceCommands::ImportDataId, "Import Data"},
                                                                {RetroServiceCommands::ImportNewGamesId, "Import New Games"},
                                                                {RetroServiceCommands::PruneMissingGamesId, "Prune Missing Games"},
                                                                {RetroServiceCommands::UpdateMetadataId, "Update Metadata"},
                                                                {RetroServiceCommands::ImportGameIdsId, "Import Game IDs Only"},
                                                                {RetroServiceCommands::HashGamesId, "Compute Hashes"},
                                                                {RetroServiceCommands::IdentifyGamesId, "Identify Games"},
                                                                {RetroServiceCommands::FilterByListFileId, "Filter By List File..."},
                                                                {"Retro.BrowseImage", "Browse Image..."}};
    for (const auto& [id, label] : expected)
    {
        GDECommand* command = commands.Find(id);
        REQUIRE_MESSAGE(command != nullptr, "no command " << id);
        CHECK(command->Label() == label);
        CHECK(command->DefaultChord().empty());
        CHECK_FALSE(command->Description().empty());
    }
}

TEST_CASE("The Collection menu holds the project-wide commands and the context menus the per-item ones")
{
    UiImportFixture f;
    GDEMenuModel model;
    f.extensions->BuildMenu("Collection", model);
    CHECK(model.IndexOfCommand("Retro.AddSystems") >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::ImportDataId)) >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::UpdateMetadataId)) >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::ImportGameIdsId)) >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::HashGamesId)) >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::IdentifyGamesId)) == model.IndexOfCommand(std::string(RetroServiceCommands::HashGamesId)) + 1);
    CHECK(model.IndexOfCommand("Retro.BrowseImage") >= 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::ImportNewGamesId)) < 0);
    CHECK(model.IndexOfCommand(std::string(RetroServiceCommands::PruneMissingGamesId)) < 0);

    const std::vector<std::string> system = ContextCommands(f, "Games/Systems/snes");
    CHECK(Has(system, RetroServiceCommands::ImportNewGamesId));
    CHECK(Has(system, RetroServiceCommands::PruneMissingGamesId));
    CHECK(Has(system, RetroServiceCommands::UpdateMetadataId));
    CHECK(Has(system, RetroServiceCommands::HashGamesId));
    CHECK(Has(system, RetroServiceCommands::IdentifyGamesId));
    CHECK_FALSE(Has(system, RetroServiceCommands::ImportDataId));
    CHECK_FALSE(Has(system, "Retro.BrowseImage"));

    // Import the games, so that there is a game to select.
    RunImport(f);
    const std::vector<std::string> game = ContextCommands(f, "Games/Systems/snes/Folder Quest");
    CHECK(Has(game, RetroServiceCommands::UpdateMetadataId));
    CHECK_FALSE(Has(game, RetroServiceCommands::ImportNewGamesId));
    CHECK_FALSE(Has(game, RetroServiceCommands::HashGamesId));
    CHECK_FALSE(Has(game, RetroServiceCommands::IdentifyGamesId));

    const std::vector<std::string> image = ContextCommands(f, "Games/Games Config/Test Image");
    CHECK(Has(image, "Retro.BrowseImage"));
    CHECK_FALSE(Has(image, RetroServiceCommands::UpdateMetadataId));
    const std::vector<std::string> folder = ContextCommands(f, "Games/Games Config/Share Folder");
    CHECK_FALSE(Has(folder, "Retro.BrowseImage"));
    for (const std::string_view id : AllIds)
        CHECK_FALSE(Has(ContextCommands(f, "Games/Systems"), id));
}

TEST_CASE("Without a project the commands are disabled")
{
    UiFixture f(true, false);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    for (const std::string_view id : AllIds)
        CHECK_FALSE(f.editor->Application().Commands().Find(id)->IsEnabled());
    CHECK_FALSE(f.editor->Application().Commands().Find("Retro.BrowseImage")->IsEnabled());
    CHECK_FALSE(extensions.Services().Jobs().IsBusy());
}

TEST_CASE("The commands are enabled by the selection and disabled while a job runs")
{
    UiImportFixture f;
    GDECommandRegistry& commands = f.ui.editor->Application().Commands();
    RetroServiceCommands& services = f.extensions->Services();

    f.ui.editor->Selection().Clear();
    CHECK(commands.Find(RetroServiceCommands::ImportDataId)->IsEnabled());
    CHECK(commands.Find(RetroServiceCommands::UpdateMetadataId)->IsEnabled());
    CHECK(commands.Find(RetroServiceCommands::HashGamesId)->IsEnabled());
    // The per-system commands need a system.
    CHECK_FALSE(commands.Find(RetroServiceCommands::ImportNewGamesId)->IsEnabled());
    CHECK_FALSE(commands.Find(RetroServiceCommands::PruneMissingGamesId)->IsEnabled());
    f.ui.Select("Games/Systems/snes");
    CHECK(commands.Find(RetroServiceCommands::ImportNewGamesId)->IsEnabled());
    CHECK(commands.Find(RetroServiceCommands::PruneMissingGamesId)->IsEnabled());
    CHECK(commands.Find("Retro.BrowseImage")->IsEnabled() == false);
    f.ui.Select("Games/Games Config/Test Image");
    CHECK(commands.Find("Retro.BrowseImage")->IsEnabled());

    // A running job disables them all, and editing stays possible.
    f.ui.Select("Games/Systems/snes");
    services.ImportData();
    REQUIRE(services.Jobs().IsBusy());
    for (const std::string_view id : AllIds)
        CHECK_FALSE(commands.Find(id)->IsEnabled());
    // A second start is refused while one runs.
    services.ImportData();
    CHECK(services.Jobs().IsBusy());

    REQUIRE(f.WaitForJobs());
    CHECK_FALSE(services.Jobs().IsBusy());
    for (const std::string_view id : {RetroServiceCommands::ImportDataId, RetroServiceCommands::UpdateMetadataId, RetroServiceCommands::HashGamesId,
                                      RetroServiceCommands::ImportGameIdsId})
        CHECK(commands.Find(id)->IsEnabled());
}

TEST_CASE("Import Data through the command creates the games, logs the summary and one undo restores the project")
{
    UiImportFixture f;
    TestLogCapture log;
    REQUIRE(f.ChildCount("Games/Systems/snes") == 0);
    const std::size_t undoBefore = f.ui.editor->Stack().Position();

    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    CHECK(f.extensions->Services().Jobs().Job()->Label().starts_with("Import Data"));
    REQUIRE(f.WaitForJobs());

    CHECK(f.ChildCount("Games/Systems/snes") == 2);
    f.ui.Find("Games/Systems/snes/Folder Quest");
    f.ui.Find("Games/Systems/snes/Other Game");
    CHECK(f.ui.editor->Documents().IsModified());
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "Import Data: added 2 game(s)") == 1);

    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(f.ChildCount("Games/Systems/snes") == 0);
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    f.ui.editor->Stack().Redo();
    CHECK(f.ChildCount("Games/Systems/snes") == 2);
}

TEST_CASE("An import runs under a modal progress dialog titled with the command, with a Cancel button")
{
    UiImportFixture f;
    f.ui.editor->Selection().Clear();
    RetroJobController& jobs = f.extensions->Services().Jobs();
    CHECK(jobs.Dialog() == nullptr);
    f.extensions->Services().ImportData();
    REQUIRE(jobs.IsBusy());
    GDEProgressDialog* dialog = jobs.Dialog();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->Title() == "Import Data");
    CHECK(dialog->IsModal());
    CHECK(f.ui.editor->MainWindow().ModalChild() == dialog);
    CHECK(dialog->IsCancellable());
    CHECK(dialog->StatusLabel()->Text() == "Import Data"); // until the first phase is reported
    REQUIRE(f.WaitForJobs());
    CHECK(jobs.Dialog() == nullptr);
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());
    CHECK(f.ChildCount("Games/Systems/snes") == 2);

    // Compute Hashes and a command with a selection use the same dialog.
    f.ui.Select("Games/Systems/snes");
    f.extensions->Services().HashGames();
    REQUIRE(jobs.Dialog() != nullptr);
    CHECK(jobs.Dialog()->Title() == "Compute Hashes (snes)");
    REQUIRE(f.WaitForJobs());
    CHECK(jobs.Dialog() == nullptr);
}

TEST_CASE("The dialog's Cancel button cancels an import and the project stays unchanged")
{
    UiImportFixture f;
    f.ui.editor->Selection().Clear();
    TestLogCapture log;
    RetroJobController& jobs = f.extensions->Services().Jobs();
    f.extensions->Services().ImportData();
    REQUIRE(jobs.Dialog() != nullptr);
    jobs.Dialog()->CancelButton()->Click(); // before the first turn: nothing was read yet
    CHECK(jobs.Dialog()->IsCancelling());
    REQUIRE(f.WaitForJobs());
    CHECK_FALSE(jobs.IsBusy());
    CHECK(f.ChildCount("Games/Systems/snes") == 0);
    CHECK_FALSE(f.ui.editor->Documents().IsModified());
    CHECK(log.Count(LogLevel::Info, "cancelled; the project was not changed") == 1);
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());
}

TEST_CASE("Undo, Redo, Save and Close do nothing while an import runs, and nothing is logged as an error")
{
    // Every stage of the import, including the apply, gets the shortcuts once; none of them may act or fail.
    bool pressedWhileRunning = false;
    for (int pumps = 0; pumps < 30; pumps += 2)
    {
        UiImportFixture f;
        TestLogCapture log;
        f.ui.editor->Selection().Clear();
        const std::size_t undoBefore = f.ui.editor->Stack().Position();
        f.extensions->Services().ImportData();
        f.Pump(pumps);
        if (f.extensions->Services().Jobs().IsBusy())
        {
            // Queued while the job runs and delivered by one turn: Undo, Redo, Save and a key that is not bound, then the window's close button.
            pressedWhileRunning = true;
            QueueChord(f, GDEKey {'z'}, GDEModifiers::Ctrl);
            QueueChord(f, GDEKey {'y'}, GDEModifiers::Ctrl);
            QueueChord(f, GDEKey {'s'}, GDEModifiers::Ctrl);
            QueueChord(f, GDEKey {'z'}, GDEModifiers::Ctrl | GDEModifiers::Shift);
            f.ui.editor->MainWindow().RequestClose();
            f.ui.editor->Application().ProcessPending();
        }
        REQUIRE(f.WaitForJobs());
        CHECK(f.ui.editor->Documents().PromptDialog() == nullptr); // no save prompt: the close request was ignored
        CHECK(f.ui.editor->Documents().Current() != nullptr);
        CHECK(f.ChildCount("Games/Systems/snes") == 2);
        CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
        CHECK(f.ui.editor->Documents().IsModified()); // not saved
        CHECK(log.Count(LogLevel::Error, "") == 0);
        CHECK(log.Count(LogLevel::Warning, "") == 0);
        // The same shortcut works as soon as the dialog is gone.
        QueueChord(f, GDEKey {'z'}, GDEModifiers::Ctrl);
        f.ui.editor->Application().ProcessPending();
        f.ui.Settle();
        CHECK(f.ui.editor->Stack().Position() == undoBefore);
        CHECK(f.ChildCount("Games/Systems/snes") == 0);
    }
    CHECK(pressedWhileRunning);
}

TEST_CASE("A source that cannot be read is a warning in the log, not a failure")
{
    UiImportFixture f;
    // The image source is marked as a ROM source but the file is not an image.
    GDItem& image = dynamic_cast<GDItem&>(f.ui.Find("Games/Games Config/Test Image"));
    REQUIRE(image.SetProperty("UseForRoms", Value::From(true)).has_value());
    REQUIRE(image.SetProperty("Filename", Value::From(std::string("no/such/Image.img"))).has_value());
    TestLogCapture log;
    RunImport(f);
    CHECK(f.ChildCount("Games/Systems/snes") == 2);
    CHECK(log.Count(LogLevel::Warning, "problem:") + log.Count(LogLevel::Warning, "Test Image") >= 1);
}

TEST_CASE("A cancelled import leaves the project unchanged, however far it got")
{
    UiImportFixture f;
    for (int pumps = 0; pumps < 6; pumps += 2)
    {
        f.ui.editor->Selection().Clear();
        f.extensions->Services().ImportData();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        f.Pump(pumps);
        if (RetroRunnerJob* job = f.extensions->Services().Jobs().Job())
            job->Cancel();
        REQUIRE(f.WaitForJobs());
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        const std::size_t games = f.ChildCount("Games/Systems/snes");
        // Either the import was stopped in time (nothing changed) or it had finished (everything changed); never half.
        CHECK((games == 0 || games == 2));
        if (games == 0)
            CHECK_FALSE(f.ui.editor->Documents().IsModified());
        if (games == 2)
        {
            f.ui.editor->Stack().Undo();
            f.ui.Settle();
            CHECK(f.ChildCount("Games/Systems/snes") == 0);
        }
    }
}

TEST_CASE("Closing the project while a job runs is safe")
{
    for (int pumps = 0; pumps < 5; pumps += 2)
    {
        UiImportFixture f;
        f.ui.editor->Selection().Clear();
        f.extensions->Services().ImportData();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        f.Pump(pumps);
        f.CloseProject();
        CHECK(f.ui.editor->Documents().Current() == nullptr);
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
        REQUIRE(f.WaitForJobs());
        for (const std::string_view id : AllIds)
            CHECK_FALSE(f.ui.editor->Application().Commands().Find(id)->IsEnabled());
    }
}

TEST_CASE("Opening another project while a job runs cancels the job")
{
    UiImportFixture f;
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    f.Pump(2);
    // The same project again: the current document is closed and replaced.
    REQUIRE(f.ui.editor->Documents().Open(f.project.Root() / "Test.rmproj"));
    f.ui.Settle();
    CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.WaitForJobs());
    f.ui.document = f.ui.editor->Documents().Current();
    REQUIRE(f.ui.document != nullptr);
    // The new document is untouched by the abandoned job.
    CHECK(f.ChildCount("Games/Systems/snes") == 0);
    CHECK_FALSE(f.ui.editor->Documents().IsModified());
}

TEST_CASE("Compute Hashes through the command sets the hashes of the imported games")
{
    UiImportFixture f;
    RunImport(f);
    REQUIRE(f.ChildCount("Games/Systems/snes") == 2);
    CHECK(f.ui.Text("Games/Systems/snes/Folder Quest", "Crc32").empty());
    TestLogCapture log;
    f.ui.Select("Games/Systems/snes");
    f.extensions->Services().HashGames();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    CHECK(f.extensions->Services().Jobs().Job()->Label().starts_with("Compute Hashes (snes)"));
    REQUIRE(f.WaitForJobs());
    CHECK_FALSE(f.ui.Text("Games/Systems/snes/Folder Quest", "Crc32").empty());
    CHECK_FALSE(f.ui.Text("Games/Systems/snes/Folder Quest", "Sha1").empty());
    CHECK(log.Count(LogLevel::Info, "Hash Games:") == 1);
}

// Imports the two snes games, gives them made-up hashes and writes a DAT file that names the first; returns the DAT folder.
static std::filesystem::path PrepareIdentify(UiImportFixture& f, bool setDatPaths)
{
    RunImport(f);
    REQUIRE(f.ChildCount("Games/Systems/snes") == 2);
    auto& quest = dynamic_cast<RetroGame&>(f.ui.Find("Games/Systems/snes/Folder Quest"));
    auto& other = dynamic_cast<RetroGame&>(f.ui.Find("Games/Systems/snes/Other Game"));
    quest.SetSha1(TestDatFiles::Sha1(1));
    other.SetSha1(TestDatFiles::Sha1(2));
    const std::filesystem::path dats = f.project.FilesRoot() / "dats";
    TestDatEntry entry;
    entry.name = "Folder Quest (USA) (Rev 2)";
    entry.sha1 = TestDatFiles::Sha1(1);
    TestDatFiles::WriteXml(dats / "snes.dat", "Made-up SNES", {entry});
    if (setDatPaths)
        dynamic_cast<GamesConfig&>(f.ui.Find("Games/Games Config")).DatPathsMutable().push_back(dats.string());
    return dats;
}

TEST_CASE("Identify Games without DAT settings says so in the log and starts nothing")
{
    UiImportFixture f;
    PrepareIdentify(f, false);
    TestLogCapture log;
    f.ui.editor->Selection().Clear();
    f.extensions->Services().IdentifyGames();
    CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());
    CHECK(f.extensions->Services().Jobs().Dialog() == nullptr);
    CHECK(log.Count(LogLevel::Warning, "Identify Games: no DAT files are named") == 1);
    CHECK(f.ui.Find("Games/Systems/snes/Folder Quest").Name() == "Folder Quest");
}

TEST_CASE("Identify Games runs under the progress dialog, names the games, logs the summary and one undo restores them")
{
    UiImportFixture f;
    PrepareIdentify(f, true);
    TestLogCapture log;
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    RetroJobController& jobs = f.extensions->Services().Jobs();
    f.ui.Select("Games/Systems/snes");
    f.extensions->Services().IdentifyGames();
    REQUIRE(jobs.IsBusy());
    GDEProgressDialog* dialog = jobs.Dialog();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->Title() == "Identify Games (snes)");
    CHECK(dialog->IsModal());
    CHECK(dialog->IsCancellable());
    REQUIRE(f.WaitForJobs());
    CHECK(jobs.Dialog() == nullptr);
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());

    f.ui.Find("Games/Systems/snes/Folder Quest (USA) (Rev 2)");
    CHECK(f.ui.Text("Games/Systems/snes/Folder Quest (USA) (Rev 2)", "DumpStatus") == "Known");
    CHECK(f.ui.Text("Games/Systems/snes/Folder Quest (USA) (Rev 2)", "IdentifiedBy") == "Made-up SNES");
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "DumpStatus") == "Unknown");
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "Identify Games: looked at 2 game(s): 1 identified, 1 unknown") == 1);

    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    f.ui.Find("Games/Systems/snes/Folder Quest");
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "DumpStatus") == "NotChecked");
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
}

TEST_CASE("The dialog's Cancel button cancels Identify Games and the project stays unchanged")
{
    UiImportFixture f;
    PrepareIdentify(f, true);
    TestLogCapture log;
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    f.ui.editor->Selection().Clear();
    RetroJobController& jobs = f.extensions->Services().Jobs();
    f.extensions->Services().IdentifyGames();
    REQUIRE(jobs.Dialog() != nullptr);
    jobs.Dialog()->CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
    CHECK_FALSE(jobs.IsBusy());
    CHECK(f.ui.editor->Stack().Position() == undoBefore);
    f.ui.Find("Games/Systems/snes/Folder Quest");
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "DumpStatus") == "NotChecked");
    CHECK(log.Count(LogLevel::Info, "Identify Games: cancelled; the project was not changed") == 1);
}

TEST_CASE("Prune Missing Games asks first and excludes the games no list has")
{
    UiImportFixture f;
    RunImport(f);
    REQUIRE(f.ChildCount("Games/Systems/snes") == 2);
    // The folder now lists one game only.
    std::vector<TestListEntry> entries;
    TestListEntry entry;
    entry.path = "./Folder Quest.sfc";
    entry.name = "Folder Quest";
    entries.push_back(entry);
    TestImportProject::WriteGameList(f.project.FilesRoot() / "share", "snes", entries);
    // The folder is scanned beside its list, so the game has to be gone from the folder too.
    std::filesystem::remove(f.project.FilesRoot() / "share" / "roms" / "snes" / "Other Game.sfc");

    RetroServiceCommands& services = f.extensions->Services();
    f.ui.Select("Games/Systems/snes");
    // No: nothing happens.
    services.PruneMissingGames();
    f.ui.Settle();
    REQUIRE(services.PruneDialog() != nullptr);
    CHECK_FALSE(services.Jobs().IsBusy());
    CHECK_FALSE(f.ui.editor->Application().Commands().Find(RetroServiceCommands::PruneMissingGamesId)->IsEnabled());
    services.PruneDialog()->Close(GDEDialogResult::Cancel);
    f.ui.Settle();
    CHECK(services.PruneDialog() == nullptr);
    CHECK_FALSE(services.Jobs().IsBusy());
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "IsIncluded") == "true");

    // Yes: the job runs and one undo brings the game back.
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    services.PruneMissingGames();
    f.ui.Settle();
    REQUIRE(services.PruneDialog() != nullptr);
    services.PruneDialog()->Close(GDEDialogResult::Yes);
    f.ui.Settle();
    REQUIRE(services.Jobs().IsBusy());
    CHECK(services.Jobs().Job()->Command() == "Prune Missing Games (snes)"); // the label is the phase by now
    REQUIRE(services.Jobs().Dialog() != nullptr);
    CHECK(services.Jobs().Dialog()->Title() == "Prune Missing Games (snes)");
    REQUIRE(f.WaitForJobs());
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "IsIncluded") == "false");
    CHECK(f.ui.Text("Games/Systems/snes/Folder Quest", "IsIncluded") == "true");
    CHECK(f.ChildCount("Games/Systems/snes") == 2);
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    f.ui.editor->Stack().Undo();
    CHECK(f.ui.Text("Games/Systems/snes/Other Game", "IsIncluded") == "true");
}

TEST_CASE("Import New Games and Update Metadata work on the selection")
{
    UiImportFixture f;
    RunImport(f);
    RetroServiceCommands& services = f.extensions->Services();
    // Nothing new: a second run plans nothing and does not add an undo entry.
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    f.ui.Select("Games/Systems/snes");
    services.ImportNewGames();
    REQUIRE(services.Jobs().IsBusy());
    CHECK(services.Jobs().Job()->Label().starts_with("Import New Games (snes)"));
    REQUIRE(f.WaitForJobs());
    CHECK(f.ui.editor->Stack().Position() == undoBefore);

    f.ui.Select("Games/Systems/snes/Folder Quest");
    services.UpdateMetadata();
    REQUIRE(services.Jobs().IsBusy());
    CHECK(services.Jobs().Job()->Label().starts_with("Update Metadata (1 game)"));
    REQUIRE(f.WaitForJobs());

    f.ui.Select("Games/Systems/snes");
    services.UpdateMetadata();
    CHECK(services.Jobs().Job()->Label().starts_with("Update Metadata (snes)"));
    REQUIRE(f.WaitForJobs());
    services.ImportGameIds();
    CHECK(services.Jobs().Job()->Label().starts_with("Import Game IDs Only"));
    REQUIRE(f.WaitForJobs());
}
