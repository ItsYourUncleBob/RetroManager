#pragma once

// A real editor (UiFixture) on a made-up project with a folder source and a miniature disk image source, for the tests of the import
// and hash commands and of the image browser. Include after <doctest/doctest.h>.

#include <chrono>
#include <string>
#include <thread>

#include "Application/GDEApplication.h"
#include "Application/GDEJobRunner.h"
#include "Dialogs/GDEMessageDialog.h"
#include "GDItem.h"
#include "Support/TestBytes.h"
#include "Support/TestImageFixture.h"
#include "Support/TestImportProject.h"
#include "Support/TestPng.h"
#include "Support/TestShareTree.h"
#include "UiTestSupport.h"
#include "Views/ImageBrowser/RetroImageBrowserPanel.h"
#include "Views/RetroEditorExtensions.h"

namespace RetroManagerTests
{

// The folder source holds two snes games with a game list; the image holds the made-up tree of the source tests (two systems, deep and
// large folders, links) plus a tiny PNG and a text file. Declaration order matters: the editor goes first, the files last.
struct UiImportFixture
{
    static constexpr const char* TinyPngPath = "/roms/snes/images/Tiny.png";
    static constexpr const char* ReadmePath = "/roms/snes/readme.txt";
    static constexpr int TinyPngWidth = 16;
    static constexpr int TinyPngHeight = 8;

    static TestShareTree MakeTree()
    {
        TestShareTree tree = TestShareTree::Everything(1024);
        tree.AddFile(TinyPngPath, TestPng::Build(TinyPngWidth, TinyPngHeight));
        tree.AddFile(ReadmePath, TestBytes::FromText("Made-up readme text.\nSecond line of the readme.\n"));
        return tree;
    }

    TestImageFixture image{"UiImportImage", 1024, MakeTree()};
    TestImportProject project;
    UiFixture ui{true, false};
    RetroManager::RetroEditorExtensions* extensions = nullptr;
    // The image source supplies the games of its game list and folders when `imageSuppliesGames`.
    explicit UiImportFixture(bool imageSuppliesGames = false) : project("UiImport")
    {
        project.AddSystem("snes");
        project.AddSystem("nes");
        std::vector<TestListEntry> entries;
        for (const char* name : {"Folder Quest", "Other Game"})
        {
            TestListEntry entry;
            entry.path = std::string("./") + name + ".sfc";
            entry.name = name;
            entries.push_back(entry);
            TestImportProject::WriteFile(project.FilesRoot() / "share" / "roms" / "snes" / entry.path);
        }
        TestImportProject::WriteGameList(project.FilesRoot() / "share", "snes", entries);
        project.AddFolder("Share Folder", "files/share", true, true);
        project.AddImage("Test Image", image.ImagePath().string(), imageSuppliesGames, imageSuppliesGames);
        project.Save();

        extensions = &RetroManager::RetroEditorExtensions::Install(*ui.editor);
        REQUIRE(ui.editor->Documents().Open(project.Root() / "Test.rmproj"));
        ui.document = ui.editor->Documents().Current();
        REQUIRE(ui.document != nullptr);
        ui.Settle();
    }

    // Runs the loop until nothing runs, queued or waits in the job runner, or the time is up.
    bool WaitForJobs(std::chrono::seconds timeout = std::chrono::seconds(60))
    {
        const auto end = std::chrono::steady_clock::now() + timeout;
        while (!ui.editor->Application().Jobs().IsIdle())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ui.Settle();
        ui.Settle();
        return true;
    }

    // Runs the loop until the panel has no task outstanding and no job runs.
    bool WaitForPanel(RetroManager::RetroImageBrowserPanel& panel, std::chrono::seconds timeout = std::chrono::seconds(60))
    {
        const auto end = std::chrono::steady_clock::now() + timeout;
        while (panel.PendingTasks() != 0 || !ui.editor->Application().Jobs().IsIdle())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ui.Settle();
        ui.Settle();
        return true;
    }

    // Closes the project; a modified one (an import is half way) is discarded at the save prompt.
    void CloseProject()
    {
        ui.editor->Documents().RequestClose();
        if (GenericData::GDEMessageDialog* prompt = ui.editor->Documents().PromptDialog())
            prompt->Close(GenericData::GDEDialogResult::Discard);
        ui.Settle();
    }

    // Runs the loop a few times (what a user interaction needs to have its immediate effects shown).
    void Pump(int rounds = 3)
    {
        for (int i = 0; i < rounds; ++i)
            ui.editor->Application().ProcessPending();
    }

    // The number of children of the item with this display path (the games of a system).
    std::size_t ChildCount(std::string_view path) const
    {
        return dynamic_cast<GenericData::GDItem&>(ui.Find(path)).Children().size();
    }
};

} // namespace RetroManagerTests
