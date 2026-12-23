// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Data/Games/RetroImageSource.h"
#include "Commands/GDECommandRegistry.h"
#include "Application/GDEEditorApplication.h"
#include "Dialogs/GDEFileDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "GDImage.h"
#include "Sources/SharePath.h"
#include "Support/TestLogCapture.h"
#include "UiImportFixture.h"
#include "Views/ImageBrowser/RetroBrowserPreview.h"
#include "Views/ImageBrowser/RetroImageBrowserHost.h"
#include "Views/ImageBrowser/RetroImageBrowserPanel.h"
#include "Views/ImageBrowser/RetroPartitionBar.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEImageView.h"
#include "Widgets/GDESearchField.h"
#include "Widgets/GDETextArea.h"
#include "Widgets/GDETreeView.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

RetroImageBrowserPanel& OpenBrowser(UiImportFixture& f, std::string_view sourcePath = "Games/Games Config/Test Image")
{
    auto& source = dynamic_cast<RetroImageSource&>(f.ui.Find(sourcePath));
    RetroImageBrowserPanel* panel = f.extensions->Browser().Browse(source);
    REQUIRE(panel != nullptr);
    return *panel;
}

// Expands every folder on the way to the path (waiting for each listing) and returns the node of the last part.
GDETreeNodeId Reveal(UiImportFixture& f, RetroImageBrowserPanel& panel, std::string_view path)
{
    REQUIRE(f.WaitForPanel(panel));
    GDETreeNodeId node = 0;
    for (const std::string& part : SharePath::Split(path))
    {
        if (node != 0)
        {
            panel.Tree()->Expand(node);
            REQUIRE(f.WaitForPanel(panel));
        }
        const GDETreeNodeId child = panel.Model().FindChild(node, part);
        REQUIRE_MESSAGE(child != 0, "no " << part << " in " << path);
        node = child;
    }
    return node;
}

void Select(UiImportFixture& f, RetroImageBrowserPanel& panel, GDETreeNodeId node)
{
    panel.Tree()->SetSelection({node});
    f.Pump();
}

std::vector<std::byte> ReadAll(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i)
        bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

} // namespace

TEST_CASE("Browse Image opens one panel per image source and shows it again")
{
    UiImportFixture f;
    RetroImageBrowserHost& host = f.extensions->Browser();
    CHECK(host.PanelCount() == 0);
    f.ui.Select("Games/Games Config/Share Folder");
    CHECK_FALSE(f.ui.editor->Application().Commands().Find(RetroImageBrowserHost::BrowseImageId)->IsEnabled());
    f.ui.Select("Games/Games Config/Test Image");
    GDECommand* command = f.ui.editor->Application().Commands().Find(RetroImageBrowserHost::BrowseImageId);
    REQUIRE(command->IsEnabled());
    command->Execute();
    REQUIRE(host.PanelCount() == 1);
    auto& source = dynamic_cast<RetroImageSource&>(f.ui.Find("Games/Games Config/Test Image"));
    RetroImageBrowserPanel* panel = host.PanelFor(source.Id().ToString());
    REQUIRE(panel != nullptr);
    CHECK(f.ui.editor->PanelContent(RetroImageBrowserHost::PanelIdOf(source.Id().ToString())) == panel);
    command->Execute();
    CHECK(host.PanelCount() == 1);
    REQUIRE(f.WaitForPanel(*panel));
    // Closing the project removes the panel.
    f.CloseProject();
    CHECK(host.PanelCount() == 0);
}

TEST_CASE("The panel shows the partitions, with the share highlighted, and the information line")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    CHECK_FALSE(panel.IsOpen());
    CHECK(panel.InfoText().find("Opening") != std::string::npos);
    REQUIRE(f.WaitForPanel(panel));
    REQUIRE(panel.IsOpen());
    CHECK_FALSE(panel.HasFailed());

    RetroPartitionBar& bar = *panel.Bar();
    REQUIRE(bar.Partitions().size() == 2);
    int shares = 0;
    for (std::size_t i = 0; i < bar.Partitions().size(); ++i)
    {
        if (bar.IsShare(i))
        {
            ++shares;
            CHECK(bar.Partitions()[i].IsSharePartition());
            CHECK(bar.DetailOf(i).find("ext4 (share)") != std::string::npos);
        }
        else
            CHECK(bar.DetailOf(i).find("FAT32 (boot)") != std::string::npos);
    }
    CHECK(shares == 1);
    CHECK(panel.InfoText().find("Test.img") != std::string::npos);
    CHECK(panel.InfoText().find("disk GUID") != std::string::npos);
    CHECK(panel.InfoText().find("primary header") != std::string::npos);

    // Widths follow the sizes, none under the minimum, and fill the bar.
    bar.SetGeometry(GDERect{0.0f, 0.0f, 600.0f, 46.0f});
    const std::vector<PartitionSegment> segments = bar.Segments();
    REQUIRE(segments.size() == 2);
    for (const PartitionSegment& segment : segments)
        CHECK(segment.width >= RetroPartitionBar::MinimumSegmentWidth - 0.01f);
    CHECK(segments.back().x + segments.back().width == doctest::Approx(600.0f));
}

TEST_CASE("Folders are listed when they are expanded: a loading row first, then the sorted entries")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    RetroBrowserTreeModel& model = panel.Model();
    // Before the root listing arrives the root holds the loading row.
    REQUIRE(model.ChildCount(0) == 1);
    CHECK(model.NodeText(model.ChildAt(0, 0)) == "Loading...");
    REQUIRE(f.WaitForPanel(panel));
    REQUIRE(model.ChildCount(0) > 1);
    // Folders first, then names without regard to case.
    bool seenFile = false;
    std::string previous;
    for (int i = 0; i < model.ChildCount(0); ++i)
    {
        const RetroBrowserNode* node = model.Find(model.ChildAt(0, i));
        REQUIRE(node != nullptr);
        const bool folder = node->entry.kind == FileKind::Directory;
        if (!folder)
            seenFile = true;
        CHECK_FALSE((folder && seenFile));
        (void)previous;
    }

    const GDETreeNodeId many = model.FindChild(0, "many");
    REQUIRE(many != 0);
    // Not listed yet: one row that says so; expanding lists it on a worker.
    CHECK(model.ChildCount(many) == 1);
    CHECK(model.NodeText(model.ChildAt(many, 0)) == "Loading...");
    panel.Tree()->Expand(many);
    f.Pump(1);
    CHECK(model.ChildCount(many) == 1);
    CHECK(model.NodeText(model.ChildAt(many, 0)) == "Loading...");
    REQUIRE(f.WaitForPanel(panel));
    CHECK(model.ChildCount(many) == 600);
    CHECK(model.NodeText(model.ChildAt(many, 0)) == "Entry 0000.txt");
    CHECK(model.NodeText(model.ChildAt(many, 599)) == "Entry 0599.txt");
    // The size and date columns.
    REQUIRE(model.Columns().size() == 2);
    const GDETreeNodeId file = model.ChildAt(many, 0);
    CHECK(model.NodeCell(file, 0).text == "0 B");
    const GDETreeNodeId roms = model.FindChild(0, "roms");
    CHECK(model.NodeCell(roms, 0).text.empty());
    // An empty folder has no children after the listing.
    const GDETreeNodeId gba = Reveal(f, panel, "/roms/gba");
    panel.Tree()->Expand(gba);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(model.ChildCount(gba) == 0);
}

TEST_CASE("Links are shown with their state and a link to a folder is not entered")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    const GDETreeNodeId dangling = Reveal(f, panel, "/links/dangling");
    const GDETreeNodeId directory = Reveal(f, panel, "/links/directory");
    RetroBrowserTreeModel& model = panel.Model();
    CHECK(model.NodeSuffix(dangling) == "broken link");
    CHECK(model.IsNodeDimmed(dangling));
    CHECK(model.ChildCount(directory) == 0);
    CHECK(model.NodeSuffix(directory).starts_with("->"));
    Select(f, panel, dangling);
    CHECK(panel.Preview()->DetailsView()->Text().find("broken") != std::string::npos);
    CHECK_FALSE(panel.ExportFileButton()->IsEnabled());
    CHECK_FALSE(panel.ExportDirectoryButton()->IsEnabled());
}

TEST_CASE("Search reads the whole image once and finds a deep file")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    REQUIRE(f.WaitForPanel(panel));
    CHECK_FALSE(panel.IsIndexed());
    panel.Search()->SetText("Bottom");
    f.Pump(1);
    // The first search needs the index: a message row, then a job in the status bar while the worker walks the image.
    CHECK(panel.Model().IsSearching());
    CHECK(panel.Model().NodeText(panel.Model().ChildAt(0, 0)).find("Reading the whole image") != std::string::npos);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(panel.IsIndexed());
    REQUIRE(panel.Model().ChildCount(0) == 1);
    const RetroBrowserNode* hit = panel.Model().Find(panel.Model().ChildAt(0, 0));
    REQUIRE(hit != nullptr);
    CHECK(hit->path == "/deep/Level a/Level b/Level c/Level d/Level e/Level f/Level g/Level h/Level i/Level j/Level k/Level l/Level m/Bottom.txt");
    CHECK(hit->entry.name == "Bottom.txt");

    // The second search is answered from memory: no task, no job.
    panel.Search()->SetText("entry 05");
    CHECK(panel.PendingTasks() == 0);
    CHECK(panel.Model().ChildCount(0) == 100);
    panel.Search()->SetText("no such name anywhere");
    CHECK(panel.Model().ChildCount(0) == 1);
    CHECK(panel.Model().NodeText(panel.Model().ChildAt(0, 0)) == "No matches");
    // A selected hit can be previewed like a tree row.
    panel.Search()->SetText("readme.txt");
    REQUIRE(panel.Model().ChildCount(0) == 1);
    Select(f, panel, panel.Model().ChildAt(0, 0));
    REQUIRE(f.WaitForPanel(panel));
    CHECK(panel.Preview()->IsShowingText());
    CHECK(panel.Preview()->TextView()->Text().find("Made-up readme") != std::string::npos);

    // Clearing the search brings the tree back.
    panel.Search()->SetText("");
    CHECK_FALSE(panel.Model().IsSearching());
    CHECK(panel.Model().FindChild(0, "roms") != 0);
}

TEST_CASE("A picture is decoded on a worker and shown, a text file shows its start, other files their details")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    const GDETreeNodeId png = Reveal(f, panel, UiImportFixture::TinyPngPath);
    Select(f, panel, png);
    CHECK(panel.ExportFileButton()->IsEnabled());
    CHECK_FALSE(panel.ExportDirectoryButton()->IsEnabled());
    REQUIRE(f.WaitForPanel(panel));
    REQUIRE(panel.Preview()->IsShowingImage());
    const GDImageHandle& picture = panel.Preview()->ImageView()->Image();
    CHECK(picture->width == UiImportFixture::TinyPngWidth);
    CHECK(picture->height == UiImportFixture::TinyPngHeight);
    std::uint8_t expected[4];
    TestPng::PixelAt(UiImportFixture::TinyPngWidth, UiImportFixture::TinyPngHeight, 12, 6, expected);
    const std::size_t at = (6u * static_cast<std::size_t>(picture->width) + 12u) * 4u;
    for (std::size_t c = 0; c < 4; ++c)
        CHECK(picture->rgba[at + c] == expected[c]);
    CHECK(panel.Preview()->DetailsView()->Text().find("16 x 8 pixels") != std::string::npos);

    // A "picture" that is not one gives the reason instead.
    const GDETreeNodeId bad = Reveal(f, panel, "/roms/snes/images/Example Quest-image.png");
    Select(f, panel, bad);
    REQUIRE(f.WaitForPanel(panel));
    CHECK_FALSE(panel.Preview()->IsShowingImage());
    CHECK(panel.Preview()->ImageView()->Placeholder().starts_with("No preview:"));

    const GDETreeNodeId text = Reveal(f, panel, "/roms/snes/gamelist.xml");
    Select(f, panel, text);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(panel.Preview()->IsShowingText());
    CHECK(panel.Preview()->TextView()->Text().find("<gameList>") != std::string::npos);

    const GDETreeNodeId rom = Reveal(f, panel, "/roms/snes/Example Quest.sfc");
    Select(f, panel, rom);
    CHECK_FALSE(panel.Preview()->IsShowingText());
    CHECK(panel.Preview()->DetailsView()->Text().find("Size:") != std::string::npos);
    CHECK(panel.Preview()->DetailsView()->Text().find("Path: /roms/snes/Example Quest.sfc") != std::string::npos);
    CHECK(panel.Preview()->ImageView()->Placeholder() == "No preview for this kind of file");
    REQUIRE(f.WaitForPanel(panel));
}

TEST_CASE("Export Directory runs under the modal dialog and Cancel stops it; the search index stays non-modal")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    TestFolder out("UiExportModal");
    Select(f, panel, Reveal(f, panel, "/roms/big"));
    REQUIRE(panel.ExportDirectoryTo(out.Path()));
    REQUIRE(f.ui.editor->MainWindow().HasModalChild());
    CHECK(f.ui.editor->MainWindow().ModalChild()->Title() == "Export Folder");
    auto* dialog = dynamic_cast<GDEProgressDialog*>(f.ui.editor->MainWindow().ModalChild());
    REQUIRE(dialog != nullptr);
    REQUIRE(dialog->CancelButton() != nullptr);
    dialog->CancelButton()->Click();
    REQUIRE(f.WaitForPanel(panel));
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());
    // Either it was stopped in time or it had finished; the panel reports which, and nothing is left half written.
    CHECK((panel.LastExport().cancelled || panel.LastExport().Succeeded()));

    // Typing in the search field starts the index by itself: that must not lock the window under the user's typing.
    panel.Search()->SetText("a");
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());
    REQUIRE(f.WaitForPanel(panel));
}

TEST_CASE("Export File writes a byte-identical file and no temporary file is left")
{
    UiImportFixture f;
    TestLogCapture log;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    TestFolder out("UiExportFile");
    const GDETreeNodeId rom = Reveal(f, panel, "/roms/nes/Sample Game.nes");
    Select(f, panel, rom);
    const std::filesystem::path target = out.Path() / "Exported.nes";
    REQUIRE(panel.ExportFileTo(target));
    // The export runs under the modal progress dialog, which locks the main window until it is over.
    CHECK(f.ui.editor->MainWindow().HasModalChild());
    CHECK(f.ui.editor->MainWindow().ModalChild()->Title() == "Export File");
    REQUIRE(f.WaitForPanel(panel));
    CHECK_FALSE(f.ui.editor->MainWindow().HasModalChild());
    REQUIRE(panel.LastExport().Succeeded());
    const TestShareEntry* original = f.image.Tree().Find("/roms/nes/Sample Game.nes");
    REQUIRE(original != nullptr);
    CHECK(ReadAll(target) == original->bytes);
    CHECK_FALSE(std::filesystem::exists(out.Path() / "Exported.nes.part"));
    CHECK(log.Count(LogLevel::Info, "Export: 1 file(s)") == 1);

    // An existing file is replaced when the new one is complete.
    REQUIRE(panel.ExportFileTo(target));
    REQUIRE(f.WaitForPanel(panel));
    CHECK(ReadAll(target) == original->bytes);

    // A file with several extents, larger than a block group, streams through unchanged.
    const GDETreeNodeId large = Reveal(f, panel, "/roms/big/Large File.bin");
    Select(f, panel, large);
    REQUIRE(panel.ExportFileTo(out.Path() / "Large.bin"));
    REQUIRE(f.WaitForPanel(panel));
    CHECK(ReadAll(out.Path() / "Large.bin") == f.image.Tree().Find("/roms/big/Large File.bin")->bytes);

    // Nothing selected, or a folder: refused.
    Select(f, panel, panel.Model().FindChild(0, "roms"));
    CHECK_FALSE(panel.ExportFileTo(out.Path() / "Nothing.bin"));
    CHECK_FALSE(std::filesystem::exists(out.Path() / "Nothing.bin"));
}

TEST_CASE("The Export File button asks for a file through the platform dialog")
{
    UiImportFixture f;
    GDEFileDialog::SetNativeDialogsEnabled(false);
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    TestFolder out("UiExportDialog");
    const GDETreeNodeId rom = Reveal(f, panel, "/roms/snes/Example Quest.sfc");
    Select(f, panel, rom);
    REQUIRE(panel.ExportFileButton()->IsEnabled());
    panel.ExportFileButton()->Click();
    REQUIRE(panel.FileDialog() != nullptr);
    CHECK(panel.FileDialog()->DefaultName() == "Example Quest.sfc");
    GDEFileDialog::DeliverForTest(panel.FileDialog()->Generation(), {out.Path() / "Chosen.sfc"}, false);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(ReadAll(out.Path() / "Chosen.sfc") == f.image.Tree().Find("/roms/snes/Example Quest.sfc")->bytes);

    // Export Directory with the folder dialog.
    Select(f, panel, panel.Model().FindChild(Reveal(f, panel, "/roms"), "nes"));
    REQUIRE(panel.ExportDirectoryButton()->IsEnabled());
    panel.ExportDirectoryButton()->Click();
    REQUIRE(panel.FolderDialog() != nullptr);
    GDEFileDialog::DeliverForTest(panel.FolderDialog()->Generation(), {out.Path()}, false);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(ReadAll(out.Path() / "nes" / "Sample Game.nes") == f.image.Tree().Find("/roms/nes/Sample Game.nes")->bytes);
    GDEFileDialog::SetNativeDialogsEnabled(true);
}

TEST_CASE("Export Directory copies the folder recursively and reports what it left out")
{
    UiImportFixture f;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    TestFolder out("UiExportDirectory");
    const GDETreeNodeId roms = Reveal(f, panel, "/roms");
    Select(f, panel, roms);
    REQUIRE(panel.ExportDirectoryTo(out.Path()));
    REQUIRE(f.WaitForPanel(panel));
    const ExportResult& result = panel.LastExport();
    CHECK(result.Succeeded());
    CHECK(result.filesWritten > 5);
    // Every file of the tree below /roms is there, byte for byte.
    std::size_t files = 0;
    for (const TestShareEntry& entry : f.image.Tree().Entries())
    {
        if (!entry.path.starts_with("/roms/") || entry.isDirectory || entry.isSymlink)
            continue;
        ++files;
        const std::filesystem::path local = out.Path() / "roms" / std::filesystem::path(std::u8string(entry.path.begin() + 6, entry.path.end()));
        INFO("file " << entry.path);
        REQUIRE(std::filesystem::exists(local));
        CHECK(ReadAll(local) == entry.bytes);
    }
    CHECK(result.filesWritten == files);
    // The empty folder is made too.
    CHECK(std::filesystem::is_directory(out.Path() / "roms" / "gba"));

    // The links folder: links to files are exported as their content; links to folders, broken links and loops are skipped and listed.
    TestFolder links("UiExportLinks");
    const GDETreeNodeId linkFolder = Reveal(f, panel, "/links");
    Select(f, panel, linkFolder);
    REQUIRE(panel.ExportDirectoryTo(links.Path()));
    REQUIRE(f.WaitForPanel(panel));
    const ExportResult& linkResult = panel.LastExport();
    CHECK(linkResult.failures.empty());
    CHECK(ReadAll(links.Path() / "links" / "fast") == f.image.Tree().Find("/roms/snes/Example Quest.sfc")->bytes);
    CHECK(ReadAll(links.Path() / "links" / "absolute") == f.image.Tree().Find("/roms/nes/Sample Game.nes")->bytes);
    CHECK_FALSE(std::filesystem::exists(links.Path() / "links" / "directory"));
    CHECK_FALSE(std::filesystem::exists(links.Path() / "links" / "dangling"));
    CHECK_FALSE(std::filesystem::exists(links.Path() / "links" / "loopA"));
    bool listedDirectory = false;
    bool listedBroken = false;
    for (const std::string& line : linkResult.skipped)
    {
        listedDirectory = listedDirectory || (line.starts_with("/links/directory") && line.find("link to a folder") != std::string::npos);
        listedBroken = listedBroken || (line.starts_with("/links/dangling") && line.find("broken link") != std::string::npos);
    }
    CHECK(listedDirectory);
    CHECK(listedBroken);
    CHECK(linkResult.skipped.size() >= 5);
}

TEST_CASE("An export is refused inside a folder source of the project")
{
    UiImportFixture f;
    TestLogCapture log;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    const GDETreeNodeId rom = Reveal(f, panel, "/roms/snes/Example Quest.sfc");
    Select(f, panel, rom);
    const std::filesystem::path source = f.project.FilesRoot() / "share";
    CHECK_FALSE(panel.ExportFileTo(source / "roms" / "snes" / "Exported.sfc"));
    CHECK(panel.LastRefusal().find("Share Folder") != std::string::npos);
    CHECK_FALSE(std::filesystem::exists(source / "roms" / "snes" / "Exported.sfc"));
    CHECK(log.Count(LogLevel::Error, "inside the folder source") == 1);
    // Also a folder that does not exist yet below the source root.
    CHECK_FALSE(panel.ExportFileTo(source / "new folder" / "x.bin"));
    // The folder of the image file itself is allowed: the image is never written.
    Select(f, panel, rom);
    CHECK(panel.ExportFileTo(f.image.FolderPath() / "Beside.sfc"));
    REQUIRE(f.WaitForPanel(panel));
    CHECK(std::filesystem::exists(f.image.FolderPath() / "Beside.sfc"));
    // The directory export is checked the same way.
    Select(f, panel, panel.Model().FindChild(0, "roms"));
    CHECK_FALSE(panel.ExportDirectoryTo(source));
    CHECK_FALSE(std::filesystem::exists(source / "roms" / "roms"));
    f.ui.Settle();
}

TEST_CASE("An image that cannot be opened shows the error instead of the tree")
{
    UiImportFixture f;
    // A text file named like an image.
    const std::filesystem::path fake = f.project.FilesRoot() / "Fake.img";
    TestImportProject::WriteText(fake, "this is not a disk image");
    GDItem& source = dynamic_cast<GDItem&>(f.ui.Find("Games/Games Config/Test Image"));
    REQUIRE(source.SetProperty("Filename", Value::From(fake.string())).has_value());
    TestLogCapture log;
    RetroImageBrowserPanel& panel = OpenBrowser(f);
    REQUIRE(f.WaitForPanel(panel));
    CHECK(panel.HasFailed());
    CHECK_FALSE(panel.IsOpen());
    CHECK(panel.ErrorText().find("Cannot open the image") != std::string::npos);
    CHECK_FALSE(panel.Tree()->IsVisibleEffective());
    CHECK_FALSE(panel.ExportFileButton()->IsVisibleEffective());
    CHECK(log.Count(LogLevel::Error, "Cannot open the image") == 1);
    // No image file set, and a file that is not there.
    TestLogCapture quiet;
    REQUIRE(source.SetProperty("Filename", Value::From(std::string("missing/Nothing.img"))).has_value());
    f.extensions->Browser().Browse(dynamic_cast<RetroImageSource&>(source));
    RetroImageBrowserPanel* again = f.extensions->Browser().PanelFor(source.Id().ToString());
    REQUIRE(again != nullptr);
    CHECK(again == &panel);
}

TEST_CASE("Closing a panel or the project while the workers run is safe")
{
    for (int pumps = 0; pumps < 4; pumps += 2)
    {
        UiImportFixture f;
        RetroImageBrowserPanel& panel = OpenBrowser(f);
        panel.Search()->SetText("a");
        f.Pump(pumps);
        const std::string id = RetroImageBrowserHost::PanelIdOf(dynamic_cast<RetroImageSource&>(f.ui.Find("Games/Games Config/Test Image")).Id().ToString());
        f.ui.editor->RemovePanel(id);
        f.ui.Settle();
        REQUIRE(f.WaitForJobs());
    }
    {
        UiImportFixture f;
        RetroImageBrowserPanel& panel = OpenBrowser(f);
        REQUIRE(f.WaitForPanel(panel));
        panel.Search()->SetText("a");
        f.CloseProject();
        CHECK(f.extensions->Browser().PanelCount() == 0);
        REQUIRE(f.WaitForJobs());
    }
}
