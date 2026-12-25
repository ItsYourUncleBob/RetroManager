// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>

#include "Application/GDEWindow.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDEProgressBar.h"
#include "Data/Games/RetroImageSource.h"
#include "UiImportFixture.h"
#include "Views/RetroListFilterResultDialog.h"
#include "Views/ImageBrowser/RetroImageBrowserHost.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDETreeView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

// Screenshots for a visual check by a person. The cases do nothing unless RETRO_SHOT_DIR names a folder; they then write
// browser.bmp, imported.bmp and progress.bmp there (made-up project, miniature image, temporary folders only).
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

void Frames(UiImportFixture& f, int frames = 4)
{
    f.ui.editor->RunFrames(frames);
}

} // namespace

TEST_CASE("[screenshot] the image browser panel on the miniature image" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.Select("Games/Games Config/Test Image");
    auto& source = dynamic_cast<RetroImageSource&>(f.ui.Find("Games/Games Config/Test Image"));
    RetroImageBrowserPanel* panel = f.extensions->Browser().Browse(source);
    REQUIRE(panel != nullptr);
    REQUIRE(f.WaitForPanel(*panel));
    const GDETreeNodeId png = [&]
    {
        GDETreeNodeId node = 0;
        for (const char* part : {"roms", "snes", "images", "Tiny.png"})
        {
            if (node != 0)
            {
                panel->Tree()->Expand(node);
                REQUIRE(f.WaitForPanel(*panel));
            }
            node = panel->Model().FindChild(node, part);
            REQUIRE(node != 0);
        }
        return node;
    }();
    panel->Tree()->SetSelection({png});
    REQUIRE(f.WaitForPanel(*panel));
    Frames(f);
    REQUIRE(f.ui.editor->MainWindow().SaveScreenshot(ShotFolder() / "browser.bmp").has_value());
}

TEST_CASE("[screenshot] the project after an import" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.WaitForJobs());
    f.ui.Select("Games/Systems/snes/Folder Quest");
    Frames(f);
    REQUIRE(f.ui.editor->MainWindow().SaveScreenshot(ShotFolder() / "imported.bmp").has_value());
}

TEST_CASE("[screenshot] the progress dialog of an import" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    GDEProgressDialog* dialog = f.extensions->Services().Jobs().Dialog();
    REQUIRE(dialog != nullptr);
    // The real dialog of a real import, held at a fixed point: the import has not had its first turn yet, so the dialog's widgets are set to
    // what a phase in the middle of the run shows, and the bar is a determinate one (an indeterminate band would depend on the time).
    dialog->Bar()->SetAnimated(false);
    dialog->Bar()->SetProgress(0.4f);
    dialog->StatusLabel()->SetText("Reading snes in Share Folder");
    dialog->LayoutNow();
    REQUIRE(dialog->SaveScreenshot(ShotFolder() / "progress.bmp").has_value());
    REQUIRE(f.WaitForJobs());
}

TEST_CASE("[screenshot] the result dialog of Filter By List File" * doctest::skip(ShotFolder().empty()))
{
    UiImportFixture f;
    ListFilterResult result;
    result.systemName = "snes";
    result.listFileName = "Snes.txt";
    result.listEntries = 12;
    result.gamesLooked = 40;
    result.included = 7;
    result.excluded = 33;
    result.maxGamesToKeep = 7;
    result.cutByLimit = 2;
    result.matched = 9;
    result.matchedByTitle = 9;
    result.unmatched = {"Imaginary Racer", "Phantom Quest", "Example Fighter II"};
    ListFilterMatch weak;
    weak.listTitle = "Example Kart";
    weak.gameName = "Example Kart: Special Cup";
    weak.score = 0.82f;
    result.lowConfidence.push_back(weak);
    weak.listTitle = "Sample Hero";
    weak.gameName = "Sample Hero - Return of the Hero";
    weak.score = 0.76f;
    result.lowConfidence.push_back(weak);
    RetroListFilterResultDialog dialog(f.ui.editor->MainWindow(), result);
    dialog.LayoutNow();
    REQUIRE(dialog.SaveScreenshot(ShotFolder() / "filter.bmp").has_value());
}
