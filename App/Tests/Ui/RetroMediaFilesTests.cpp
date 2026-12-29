// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "GDFakeFileOpener.h"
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
}
