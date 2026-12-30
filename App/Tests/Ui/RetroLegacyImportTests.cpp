// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include "Application/GDEEditorMenus.h"
#include "Application/GDEJobRunner.h"
#include "Commands/GDECommandRegistry.h"
#include "Dialogs/GDEFileDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestLegacyImport.h"
#include "Support/TestLogCapture.h"
#include "UiTestSupport.h"
#include "Views/RetroLegacyImportCommands.h"
#include "Views/RetroLegacyImportDialog.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

bool WaitForJobs(UiFixture& f, std::chrono::seconds timeout = std::chrono::seconds(60))
{
    const auto end = std::chrono::steady_clock::now() + timeout;
    while (!f.editor->Application().Jobs().IsIdle())
    {
        if (std::chrono::steady_clock::now() > end)
            return false;
        f.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    f.Settle();
    f.Settle();
    return true;
}

// Opens the dialog the way the command does and fills it from `request`.
RetroLegacyImportDialog& OpenDialog(UiFixture& f, const LegacyImportRequest& request)
{
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    extensions.LegacyImport().ImportLegacyProject();
    f.Settle();
    REQUIRE(extensions.LegacyImport().Dialog() != nullptr);
    RetroLegacyImportDialog& dialog = *extensions.LegacyImport().Dialog();
    dialog.GamesField()->SetText(request.batoceraFile.generic_string());
    dialog.ScraperField()->SetText(request.scraperFile.generic_string());
    dialog.FolderField()->SetText(request.projectFolder.generic_string());
    dialog.NameField()->SetText(request.projectName);
    return dialog;
}

} // namespace

TEST_CASE("Import Legacy Project: the command is in the File menu between Open and Save")
{
    UiFixture f(true, false);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    const GDECommand* command = f.editor->Application().Commands().Find(RetroLegacyImportCommands::ImportLegacyProjectId);
    REQUIRE(command != nullptr);
    CHECK(command->Label() == "Import Legacy Project...");
    CHECK(extensions.LegacyImport().CanImportLegacyProject());

    GDEMenuModel model;
    f.editor->Menus().BuildMenu("File", model);
    const int open = model.IndexOfCommand("File.Open");
    const int import = model.IndexOfCommand(std::string(RetroLegacyImportCommands::ImportLegacyProjectId));
    const int save = model.IndexOfCommand("File.Save");
    REQUIRE(import >= 0);
    CHECK(import > open);
    CHECK(import < save);
}

TEST_CASE("Import Legacy Project: the dialog shows the four fields and refuses what cannot be imported")
{
    UiFixture f(true, false);
    TestLogCapture log;
    TestFolder folder("UiLegacyDialog");
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    extensions.LegacyImport().ImportLegacyProject();
    f.Settle();
    RetroLegacyImportDialog* dialog = extensions.LegacyImport().Dialog();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->Title() == "Import Legacy Project");
    CHECK(dialog->GamesField() != nullptr);
    CHECK(dialog->ScraperField() != nullptr);
    CHECK(dialog->FolderField() != nullptr);
    CHECK(dialog->NameField() != nullptr);

    // Nothing filled in.
    CHECK_FALSE(dialog->Accept());
    CHECK_FALSE(dialog->ErrorLabel()->Text().empty());
    CHECK(log.Count(LogLevel::Error, "Import Legacy Project: ") >= 1);
    CHECK(extensions.LegacyImport().Dialog() == dialog);

    const LegacyImportRequest good = TestLegacyImport::ExampleRequest(folder.Path(), true);
    dialog->GamesField()->SetText(good.batoceraFile.generic_string());
    CHECK_FALSE(dialog->Accept()); // no folder, no name
    dialog->FolderField()->SetText(good.projectFolder.generic_string());
    dialog->NameField()->SetText("bad/name");
    CHECK_FALSE(dialog->Accept());
    dialog->NameField()->SetText("Imported");
    // The folder of the old files is refused.
    dialog->FolderField()->SetText(good.batoceraFile.parent_path().generic_string());
    CHECK_FALSE(dialog->Accept());
    CHECK(dialog->ErrorLabel()->Text().find("folder of the old project files") != std::string::npos);
    // A wrong kind of file for the scraper project field.
    dialog->FolderField()->SetText(good.projectFolder.generic_string());
    dialog->ScraperField()->SetText(good.batoceraFile.generic_string());
    CHECK_FALSE(dialog->Accept());
    CHECK(extensions.LegacyImport().Dialog() == dialog);

    dialog->ScraperField()->SetText("");
    CHECK(dialog->Accept());
    f.Settle();
    CHECK(extensions.LegacyImport().Dialog() == nullptr);
    REQUIRE(WaitForJobs(f));
    CHECK(f.editor->Documents().Current() != nullptr);
}

TEST_CASE("Import Legacy Project: Browse fills the field, and the project is named after the game project file")
{
    UiFixture f(true, false);
    TestFolder folder("UiLegacyBrowse");
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    extensions.LegacyImport().ImportLegacyProject();
    f.Settle();
    RetroLegacyImportDialog* dialog = extensions.LegacyImport().Dialog();
    REQUIRE(dialog != nullptr);

    GDEFileDialog::SetNativeDialogsEnabled(false);
    dialog->BrowseGames();
    REQUIRE(dialog->FileDialog() != nullptr);
    REQUIRE(dialog->FileDialog()->IsWaiting());
    GDEFileDialog::DeliverForTest(dialog->FileDialog()->Generation(), {TestLegacyImport::DataFile("Example.batoceraproj")}, false);
    f.Settle();
    CHECK(dialog->GamesField()->Text().find("Example.batoceraproj") != std::string::npos);
    CHECK(dialog->NameField()->Text() == "Example");

    dialog->BrowseFolder();
    REQUIRE(dialog->FileDialog()->IsWaiting());
    GDEFileDialog::DeliverForTest(dialog->FileDialog()->Generation(), {folder.Path() / "New"}, false);
    f.Settle();
    CHECK(dialog->FolderField()->Text().find("New") != std::string::npos);
    GDEFileDialog::SetNativeDialogsEnabled(true);
    dialog->Close(GDEDialogResult::Cancel);
    f.Settle();
    CHECK(extensions.LegacyImport().Dialog() == nullptr);
}

TEST_CASE("Import Legacy Project: Import runs under the progress dialog, opens the new clean project and reports")
{
    UiFixture f(true, false);
    TestLogCapture log;
    TestFolder folder("UiLegacyImport");
    const LegacyImportRequest request = TestLegacyImport::ExampleRequest(folder.Path(), true);
    RetroLegacyImportDialog& dialog = OpenDialog(f, request);
    REQUIRE(dialog.Accept());
    f.Settle();
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    CHECK(extensions.LegacyImport().IsImporting());
    CHECK_FALSE(extensions.LegacyImport().CanImportLegacyProject());
    REQUIRE(WaitForJobs(f));

    // The new project is open and saved.
    GDDocument* document = f.editor->Documents().Current();
    REQUIRE(document != nullptr);
    CHECK_FALSE(f.editor->Documents().IsModified());
    CHECK(document->Path().filename() == "Imported.rmproj");
    CHECK(fs::exists(request.projectFolder / "Imported.rmproj"));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(request)));
    f.document = document;
    CHECK(f.Text("Games/Systems/snes", "System") == "snes");
    CHECK_FALSE(extensions.LegacyImport().IsImporting());
    CHECK(extensions.LegacyImport().CanImportLegacyProject());

    // The report is in the Output panel: the summary, counts and the reasons as warnings.
    CHECK(log.Count(LogLevel::Info, "Import Legacy Project: done, 3 systems, 8 games, 3 scraper games, 4 media records, 10 skipped") == 1);
    CHECK(log.Count(LogLevel::Info, "BatoceraGame: read 10, converted 8, skipped 2") == 1);
    CHECK(log.Count(LogLevel::Warning, "skipped: BatoceraSystem: the system table has no such system (1), first: xyzsystem (2 games)") == 1);
    CHECK(log.Count(LogLevel::Info, "note: Check the scrape cache folder") == 1);
    CHECK(log.Count(LogLevel::Error, "") == 0);
}

TEST_CASE("Import Legacy Project: cancel leaves no project folder and the old files as they were")
{
    UiFixture f(true, false);
    TestLogCapture log;
    TestFolder folder("UiLegacyCancel");
    const LegacyImportRequest request = TestLegacyImport::ExampleRequest(folder.Path(), true);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    const auto before = fs::last_write_time(request.batoceraFile);
    REQUIRE(extensions.LegacyImport().StartImport(request));
    f.Settle();
    GDEProgressDialog* progress = extensions.LegacyImport().Progress();
    REQUIRE(progress != nullptr);
    progress->RequestCancel();
    REQUIRE(WaitForJobs(f));
    CHECK_FALSE(fs::exists(request.projectFolder));
    CHECK_FALSE(fs::exists(LegacyImportRunner::StagingFolder(request)));
    CHECK(fs::last_write_time(request.batoceraFile) == before);
    CHECK(f.editor->Documents().Current() == nullptr);
    CHECK(log.Count(LogLevel::Info, "cancelled; nothing was written") == 1);
    CHECK_FALSE(extensions.LegacyImport().IsImporting());
}

TEST_CASE("Import Legacy Project: a file of the wrong kind fails with the reason and opens nothing")
{
    UiFixture f(true, false);
    TestLogCapture log;
    TestFolder folder("UiLegacyFail");
    LegacyImportRequest request = TestLegacyImport::ExampleRequest(folder.Path(), true);
    request.scraperFile = TestLegacyImport::DataFile("Example.batoceraproj");
    // The dialog only checks the extension: the wrong kind shows up when the file is read.
    request.scraperFile = folder.Path() / "Wrong.scraperproj";
    fs::copy_file(TestLegacyImport::DataFile("Example.batoceraproj"), request.scraperFile);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    REQUIRE(extensions.LegacyImport().StartImport(request));
    REQUIRE(WaitForJobs(f));
    CHECK(f.editor->Documents().Current() == nullptr);
    CHECK_FALSE(fs::exists(request.projectFolder));
    CHECK(log.Count(LogLevel::Error, "This is not a RetroScraper project") == 1);
}
