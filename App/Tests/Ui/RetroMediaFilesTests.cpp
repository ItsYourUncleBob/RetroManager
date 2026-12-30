// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>
#include <memory>
#include <typeinfo>

#include "GDFakeFileOpener.h"
#include "GDWindowsFileOpener.h"
#include "RetroManager/RetroStartup.h"
#include "Views/RetroEditorExtensions.h"
#include "UiTestSupport.h"
#include "Support/TestScreenScraperAnswers.h"
#include "UiMediaFixture.h"
#include "Views/RetroMediaCellModel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

const GDEMenuItem* MenuItem(const GDEMenuModel& model, int tag)
{
    for (const GDEMenuItem& item : model.Items())
        if (item.kind == GDEMenuItem::Kind::Custom && item.tag == tag)
            return &item;
    return nullptr;
}

std::unique_ptr<GDFileOpener> MakeFake()
{
    return std::make_unique<GDFakeFileOpener>();
}

std::string Video()
{
    std::string bytes("\0\0\0\x18" "ftypmp42\0\0\0\0mp42isom", 24);
    bytes.resize(3000, 'v');
    return bytes;
}

// The made-up project with a Video and a Manual slot that ScreenScraper fills (the fake HTTP client answers), scraped for Mystic Quest.
struct FileCells
{
    UiMediaFixture m;
    GDFakeFileOpener opener;
    explicit FileCells(const std::string& name) : m(name, false)
    {
        m.f.data.AddSlot("Video", GameImageMediaType::Video, ImageSource::ScreenScraperOnly);
        m.f.data.AddSlot("Manual", GameImageMediaType::Manual, ImageSource::ScreenScraperOnly);
        // Nothing supplies a spine: this slot stays empty.
        m.f.data.AddSlot("Spine", GameImageMediaType::BoxSpine, ImageSource::ScreenScraperOnly);
        m.f.data.http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfoWithFiles("3000", "2000")));
        m.f.data.http.Route("mediaManuelJeu.php", TestScrapeHttp::Answer(200, "%PDF-1.4\n" + std::string(1991, 'm')));
        m.f.data.http.Route("media=video", TestScrapeHttp::Answer(200, Video()));
        m.f.Open();
        m.Panel().SetFileOpener(&opener);
        m.ScrapeMystic();
    }
};

} // namespace

TEST_SUITE("RetroMediaPanel files")
{
    TEST_CASE("A video and a manual cell show their kind, extension and size, never a thumbnail")
    {
        FileCells c("UiMediaFiles");
        const int video = c.m.ItemOf("Video");
        const int manual = c.m.ItemOf("Manual");
        REQUIRE(video >= 0);
        REQUIRE(manual >= 0);
        const MediaCell* cell = c.m.Panel().Model().CellAt(video);
        REQUIRE(cell->resolved);
        CHECK(cell->fileKind == MediaKind::Video);
        CHECK(c.m.Panel().Model().CellAt(manual)->fileKind == MediaKind::Document);
        const RetroMediaCellLook look = c.m.Panel().Model().Look(video);
        CHECK(look.file.empty());
        CHECK(look.kindIcon == "retro_video");
        CHECK(look.kindText == "MP4");
        CHECK(look.line3 == "MP4, 2.9 KB");
        const RetroMediaCellLook manualLook = c.m.Panel().Model().Look(manual);
        CHECK(manualLook.kindIcon == "retro_manual");
        CHECK(manualLook.line3.find("PDF, ") == 0);
        // A picture cell still shows its picture.
        CHECK(c.m.Panel().Model().Look(c.m.ItemOf("Box")).kindIcon.empty());
    }

    TEST_CASE("Open in Default Program and Show in Folder hand the file of the cell to the opener, and only when the cell has one")
    {
        FileCells c("UiMediaOpen");
        const int video = c.m.ItemOf("Video");
        REQUIRE(video >= 0);
        const MediaCell* cell = c.m.Panel().Model().CellAt(video);
        const std::filesystem::path file = cell->file;
        GDEMenuModel model;
        c.m.Panel().BuildMenuFor(video, model);
        REQUIRE(MenuItem(model, RetroMediaPanel::TagOpen) != nullptr);
        CHECK(MenuItem(model, RetroMediaPanel::TagOpen)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagShowInFolder)->enabled);
        CHECK(c.m.Panel().OpenInDefaultProgram(video));
        REQUIRE(c.opener.Opened().size() == 1);
        CHECK(c.opener.Opened()[0] == file);
        CHECK(c.m.Panel().ShowInFolder(video));
        REQUIRE(c.opener.Shown().size() == 1);
        CHECK(c.opener.Shown()[0] == file);
        // Use Local Image is not offered for a video.
        CHECK_FALSE(c.m.Panel().CanUseLocalImage(video));
        // A failing opener shows an error.
        c.opener.FailWith("no program");
        CHECK_FALSE(c.m.Panel().OpenInDefaultProgram(video));
    }

    TEST_CASE("Without an opener the two commands are disabled, and a picture cell has nothing to open")
    {
        FileCells c("UiMediaNoOpener");
        c.m.Panel().SetFileOpener(nullptr);
        const int video = c.m.ItemOf("Video");
        CHECK_FALSE(c.m.Panel().CanOpenFile(video));
        CHECK_FALSE(c.m.Panel().OpenInDefaultProgram(video));
        CHECK(c.opener.Opened().empty());
        c.m.Panel().SetFileOpener(&c.opener);
    }

    TEST_CASE("Every cell that shows a file offers the two commands, enabled when the file exists; a mix cell and an empty slot have them disabled")
    {
        FileCells c("UiMediaEveryCell");
        const int box = c.m.ItemOf("Box");
        REQUIRE(box >= 0);
        // An empty slot: both are there and disabled.
        const int logo = c.m.ItemOf("Spine");
        REQUIRE(logo >= 0);
        REQUIRE_FALSE(c.m.Panel().Model().CellAt(logo)->resolved);
        {
            GDEMenuModel model;
            c.m.Panel().BuildMenuFor(logo, model);
            REQUIRE(MenuItem(model, RetroMediaPanel::TagOpen) != nullptr);
            CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagOpen)->enabled);
            CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagShowInFolder)->enabled);
        }
        // A picture cell filled by a local image: both are enabled, and hand its file to the opener (this is how a picture is viewed).
        const std::filesystem::path png = c.m.MakePng("Box.png");
        CHECK(c.m.Panel().UseLocalImageFile(box, png, false));
        const int again = c.m.ItemOf("Box");
        const MediaCell* boxCell = c.m.Panel().Model().CellAt(again);
        REQUIRE(boxCell->resolved);
        REQUIRE(boxCell->fileKind == MediaKind::Picture);
        GDEMenuModel model;
        c.m.Panel().BuildMenuFor(again, model);
        REQUIRE(MenuItem(model, RetroMediaPanel::TagOpen) != nullptr);
        CHECK(MenuItem(model, RetroMediaPanel::TagOpen)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagShowInFolder)->enabled);
        CHECK(c.m.Panel().OpenInDefaultProgram(again));
        REQUIRE(c.opener.Opened().size() == 1);
        CHECK(c.opener.Opened()[0] == boxCell->file);
        // A cell of a file that is gone is disabled.
        const int video = c.m.ItemOf("Video");
        const std::filesystem::path file = c.m.Panel().Model().CellAt(video)->file;
        std::filesystem::remove(file);
        CHECK_FALSE(c.m.Panel().CanOpenFile(video));
        // Errors of the opener are shown by the panel (the last error says which command).
        std::ofstream(file, std::ios::binary) << "x";
        c.opener.FailWith("no program for this type");
        CHECK_FALSE(c.m.Panel().OpenInDefaultProgram(video));
        CHECK(c.m.Panel().LastError().find("Open in Default Program: no program for this type") == 0);
    }

    TEST_CASE("The real start-up path installs the platform's opener in the Media panel, and the tests' own factory installs a fake")
    {
        // The editor and its extensions go through RetroStartup::OnEditorCreated, which is what main() hands to the launcher.
        UiFixture f(true, false);
        RetroEditorExtensions::Uninstall();
        RetroEditorExtensions::SetFileOpenerFactory(nullptr);
        RetroStartup::OnEditorCreated(*f.editor);
        RetroEditorExtensions& real = RetroEditorExtensions::Install(*f.editor);
        // Only the kind is looked at: the opener is never called.
        const GDFileOpener* opener = real.MediaPanel().FileOpener();
        REQUIRE(opener != nullptr);
        CHECK(opener == &real.FileOpener());
        CHECK(typeid(*opener) == typeid(GDWindowsFileOpener));
        // Put the guard back: nothing after this installs a real opener.
        RetroEditorExtensions::Uninstall();
        RetroEditorExtensions::SetFileOpenerFactory(&MakeFake);
        RetroStartup::OnEditorCreated(*f.editor);
        CHECK(typeid(*RetroEditorExtensions::Install(*f.editor).MediaPanel().FileOpener()) == typeid(GDFakeFileOpener));
    }

    TEST_CASE("The alternatives icon: a video and a manual with one candidate show none; a slot with several shows it and its dialog lists several")
    {
        FileCells c("UiMediaIcon");
        const int video = c.m.ItemOf("Video");
        const int manual = c.m.ItemOf("Manual");
        const int box = c.m.ItemOf("Box");
        REQUIRE(video >= 0);
        REQUIRE(manual >= 0);
        REQUIRE(box >= 0);
        // The icon and the node's stored flag agree for the single-candidate cells.
        CHECK_FALSE(c.m.Panel().Model().Look(video).alternatives);
        CHECK_FALSE(c.m.Panel().Model().Look(manual).alternatives);
        CHECK_FALSE(c.m.NodeOf("Video")->HasAlternatives());
        CHECK_FALSE(c.m.NodeOf("Manual")->HasAlternatives());
        // Opening the dialog of the video lists the one picture it shows and nothing else.
        REQUIRE(c.m.Panel().ViewAlternatives(video));
        RetroAlternativesDialog* videoDialog = c.m.Panel().AlternativesDialog();
        REQUIRE(videoDialog != nullptr);
        REQUIRE(c.m.f.PumpUntil([&] { return !videoDialog->IsSearching(); }));
        CHECK(videoDialog->Model().ItemCount() <= 1);
        videoDialog->RequestClose();
        REQUIRE(c.m.f.PumpUntil([&] { return c.m.Panel().AlternativesDialog() == nullptr; }));

        // The Box slot has more than one candidate (the made-up LaunchBox data): the icon shows and the dialog lists more than one.
        CHECK(c.m.Panel().Model().Look(box).alternatives);
        REQUIRE(c.m.Panel().ViewAlternatives(box));
        RetroAlternativesDialog* boxDialog = c.m.Panel().AlternativesDialog();
        REQUIRE(boxDialog != nullptr);
        REQUIRE(c.m.f.PumpUntil([&] { return !boxDialog->IsSearching(); }));
        CHECK(boxDialog->Model().ItemCount() > 1);
        boxDialog->RequestClose();
        REQUIRE(c.m.f.PumpUntil([&] { return c.m.Panel().AlternativesDialog() == nullptr; }));
    }
}

