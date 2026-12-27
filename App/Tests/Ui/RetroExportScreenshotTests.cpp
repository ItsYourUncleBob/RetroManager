// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Games/RetroFolderSource.h"
#include "Dialogs/GDEProgressDialog.h"
#include "GDRegistry.h"
#include "UiImportFixture.h"
#include "Views/RetroExportCommands.h"
#include "Views/RetroExportPlanDialog.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEProgressBar.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

// Screenshots of the export dialogs for a visual check by a person. The cases do nothing unless RETRO_SHOT_DIR names a folder; they then write
// exportplan.bmp and exportprogress.bmp there (made-up project, temporary folders only).
namespace
{

std::filesystem::path ShotFolder()
{
#ifdef _WIN32
    char* folder = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&folder, &length, "RETRO_SHOT_DIR") != 0 || folder == nullptr)
        return {};
    const std::filesystem::path result(folder);
    std::free(folder);
    return result;
#else
    const char* folder = std::getenv("RETRO_SHOT_DIR");
    return folder == nullptr ? std::filesystem::path() : std::filesystem::path(folder);
#endif
}

} // namespace

namespace
{

// A project with games imported, a BIOS list and a destination folder, for the screenshots of the export dialogs.
struct ExportShotProject
{
    explicit ExportShotProject(UiImportFixture& fixture, int extraGames = 0, bool missingBios = false) : f(fixture)
    {
        f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
        dynamic_cast<RetroFolderSource&>(f.ui.Find("Games/Games Config/Share Folder")).SetUseForBios(true);
        const std::filesystem::path share = f.project.FilesRoot() / "share";
        if (missingBios)
        {
            TestImportProject::WriteFile(share / "bios/readme.txt", "snes:\n bios/example_bios_a.bin\n bios/example_bios_b.bin\n bios/example_bios_c.bin\n");
        }
        else
        {
            TestImportProject::WriteFile(share / "bios/readme.txt", "snes:\n bios/example_bios.bin\n bios/example_missing.bin\n");
            TestImportProject::WriteFile(share / "bios/example_bios.bin", std::string(300000, 'b'));
        }
        for (const char* name : {"Folder Quest", "Other Game"})
            TestImportProject::WriteFile(share / "roms" / "snes" / (std::string("./") + name + ".sfc"), std::string(5 * 1024 * 1024, 'r'));
        if (extraGames > 0)
        {
            std::vector<TestListEntry> entries;
            for (const char* name : {"Folder Quest", "Other Game"})
            {
                TestListEntry entry;
                entry.path = std::string("./") + name + ".sfc";
                entry.name = name;
                entries.push_back(entry);
            }
            for (int i = 1; i <= extraGames; ++i)
            {
                TestListEntry entry;
                entry.name = "Example Game " + std::to_string(i);
                entry.path = "./" + entry.name + ".sfc";
                TestImportProject::WriteFile(share / "roms" / "snes" / entry.path, std::string(200000, 'g'));
                entries.push_back(entry);
            }
            TestImportProject::WriteGameList(share, "snes", entries);
        }
        f.ui.editor->Selection().Clear();
        f.extensions->Services().ImportData();
        REQUIRE(f.WaitForJobs());
        GDItem* destinations = nullptr;
        for (const auto& child : f.ui.document->Root()->Children())
        {
            if (dynamic_cast<Destinations*>(child.get()) != nullptr)
                destinations = child.get();
        }
        REQUIRE(destinations != nullptr);
        auto created = GDRegistry::Instance().Create<Destination>(CreateMode::New);
        created->SetName("Staging folder");
        const std::filesystem::path root = f.project.Root() / "dest_staging";
        std::filesystem::create_directories(root);
        created->SetRootPath(root.generic_string());
        destination = created.get();
        REQUIRE(destinations->AddChild(std::move(created)).has_value());
        f.ui.editor->Selection().Set({destination});
        f.ui.Settle();
    }

    UiImportFixture& f;
    Destination* destination = nullptr;
};

} // namespace

TEST_CASE("[screenshot] the plan dialog of Export Data" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    ExportShotProject shot(f);
    f.extensions->Export().ExportData();
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (f.extensions->Export().PlanDialog() == nullptr && std::chrono::steady_clock::now() < end)
    {
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    RetroExportPlanDialog* dialog = f.extensions->Export().PlanDialog();
    REQUIRE(dialog != nullptr);
    dialog->LayoutNow();
    REQUIRE(dialog->SaveScreenshot(ShotFolder() / "exportplan.bmp").has_value());
    dialog->CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
}

TEST_CASE("[screenshot] the progress dialog of an export" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    ExportShotProject shot(f);
    f.extensions->Export().ExportData();
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (f.extensions->Export().PlanDialog() == nullptr && std::chrono::steady_clock::now() < end)
    {
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    RetroExportPlanDialog* plan = f.extensions->Export().PlanDialog();
    REQUIRE(plan != nullptr);
    plan->ExportButton()->Click();
    GDEProgressDialog* dialog = f.extensions->Services().Jobs().Dialog();
    REQUIRE(dialog != nullptr);
    // The real dialog of a real export, held at a fixed point: the job has not had its first turn yet, so the widgets are set to what a
    // copy in the middle of the run shows, and the bar is a determinate one.
    dialog->Bar()->SetAnimated(false);
    dialog->Bar()->SetProgress(0.4f);
    dialog->StatusLabel()->SetText("Copying file 2 of 4 (4.1 MB of 10.3 MB): roms/snes/Other Game.sfc");
    dialog->LayoutNow();
    REQUIRE(dialog->SaveScreenshot(ShotFolder() / "exportprogress.bmp").has_value());
    REQUIRE(f.WaitForJobs());
}

namespace
{

// Runs the plan dialog of `mode`, and presses Export when `press` (waiting until the run ends).
RetroExportPlanDialog& OpenPlan(UiImportFixture& f, ExportMode mode)
{
    f.extensions->Export().Run(mode);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (f.extensions->Export().PlanDialog() == nullptr && std::chrono::steady_clock::now() < end)
    {
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    RetroExportPlanDialog* dialog = f.extensions->Export().PlanDialog();
    REQUIRE(dialog != nullptr);
    return *dialog;
}

void ExportNow(UiImportFixture& f)
{
    OpenPlan(f, ExportMode::Everything).ExportButton()->Click();
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while ((f.extensions->Export().IsBusy() || !f.ui.editor->Application().Jobs().IsIdle()) && std::chrono::steady_clock::now() < end)
    {
        f.ui.editor->Application().ProcessPending();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    f.ui.Settle();
}

} // namespace

TEST_CASE("[screenshot] the plan dialog with a removal, a replacement and additions" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    ExportShotProject shot(f);
    ExportNow(f);
    // a game is left out, a ROM changed in the source, and two files of the destination are gone
    REQUIRE(f.ui.Find("Games/Systems/snes/Other Game").SetProperty("IsIncluded", Value::From(false)).has_value());
    const std::filesystem::path share = f.project.FilesRoot() / "share";
    TestImportProject::WriteFile(share / "roms" / "snes" / "./Folder Quest.sfc", std::string(6 * 1024 * 1024, 'q'));
    const std::filesystem::path root(shot.destination->RootPath());
    std::filesystem::remove(root / "bios/example_bios.bin");
    std::filesystem::remove(root / "roms/snes/gamelist.xml");
    RetroExportPlanDialog& dialog = OpenPlan(f, ExportMode::Everything);
    dialog.LayoutNow();
    REQUIRE(dialog.SaveScreenshot(ShotFolder() / "exportplan_remove.bmp").has_value());
    dialog.CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
}

TEST_CASE("[screenshot] the plan dialog with many additions and a missing BIOS" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    ExportShotProject shot(f, 40, true);
    RetroExportPlanDialog& dialog = OpenPlan(f, ExportMode::Everything);
    dialog.LayoutNow();
    REQUIRE(dialog.SaveScreenshot(ShotFolder() / "exportplan_many.bmp").has_value());
    dialog.CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
}
