// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Games/RetroGame.h"
#include "Dialogs/GDEProgressDialog.h"
#include "GDImage.h"
#include "GDRegistry.h"
#include "Support/TestLogCapture.h"
#include "Support/TestPixels.h"
#include "UiMixFixture.h"
#include "Views/Jobs/ExportPlanJob.h"
#include "Views/RetroExportCommands.h"
#include "Views/RetroExportPlanDialog.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDEButton.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

// Export Data and Export New Data end to end with media: one scraped slot with an output tag ("box") and one marquee mix ("marquee", composed by the
// export), through the plan dialog and the progress dialogs of a real editor on SDL's dummy video driver. Made-up data in temporary folders only.
namespace
{

constexpr Color Red{255, 0, 0, 255};

struct MediaExportOptions
{
    // A second slot with the output tag of the first.
    bool duplicateTag = false;
    // A second mix whose only layout needs the logo, which one of the two games does not have.
    bool strictMix = false;
};

// The mix project of UiMixFixture (two games, Mystic Quest with a logo, Zeta Quest without; the mix "Marquee" has a fallback, so both get a picture),
// a folder source with the two ROMs, a slot "Box" with the tag "box" that has a picture for Mystic Quest only, and a destination "Device".
struct MediaExportFixture
{
    explicit MediaExportFixture(const std::string& name, MediaExportOptions options = {}) : f(name, false)
    {
        TestMixFixture& mix = f.mix;
        mix.project.AddFolder("main", "files/main", true, true);
        for (const char* game : {"Mystic Quest", "Zeta Quest"})
            TestImportProject::WriteFile(mix.project.FilesRoot() / "main" / "roms" / "snes" / (std::string(game) + ".sfc"), std::string("rom of ") + game);
        auto* mystic = dynamic_cast<RetroGame*>(mix.Document().Find(f.mystic));
        REQUIRE(mystic != nullptr);
        ScraperGameMediaConfig* slot = mix.AddSlot("Box", GameImageMediaType::BoxFront);
        slot->SetOutputTag("box");
        boxPicture = mix.GiveGameImage(*mystic, *slot, GameImageMediaType::BoxFront, 8, 4, Red);
        if (options.duplicateTag)
            mix.AddSlot("Box Two", GameImageMediaType::BoxBack)->SetOutputTag("box");
        if (options.strictMix)
        {
            MixImage* strict = mix.AddMix("Strict Mix", 64, 32);
            auto* source = dynamic_cast<MixGameMediaSource*>(mix.Document().Find(f.logoSource));
            REQUIRE(source != nullptr);
            MixLayer* layer = mix.AddLayer(*strict, "Logo", source);
            TestValues::SetEnum(*layer->Transform(), "SizeMode", "Stretch");
            TestValues::SetVector2(*layer->Transform(), "FitSize", 64.0f, 32.0f);
            mix.AddMixConfig("Strict", "strict", strict);
        }
        f.Open();

        GDItem* destinations = nullptr;
        for (const auto& child : f.ui.document->Root()->Children())
        {
            if (dynamic_cast<Destinations*>(child.get()) != nullptr)
                destinations = child.get();
        }
        REQUIRE(destinations != nullptr);
        auto created = GDRegistry::Instance().Create<Destination>(CreateMode::New);
        created->SetName("Device");
        fs::create_directories(Root());
        created->SetRootPath(Root().generic_string());
        destination = created.get();
        REQUIRE(destinations->AddChild(std::move(created)).has_value());
        f.ui.Settle();
        f.ui.editor->Selection().Set({destination});
        f.ui.Settle();
    }

    fs::path Root() const { return f.mix.ProjectFolder() / "dest_device"; }
    RetroExportCommands& Export() { return f.extensions->Export(); }

    // Starts the command and waits for its plan dialog.
    RetroExportPlanDialog& Plan(ExportMode mode)
    {
        Export().Run(mode);
        REQUIRE(f.PumpUntil([&] { return Export().PlanDialog() != nullptr || !Export().IsBusy(); }));
        RetroExportPlanDialog* dialog = Export().PlanDialog();
        REQUIRE(dialog != nullptr);
        f.ui.Settle();
        return *dialog;
    }

    void WaitForRuns(std::size_t count)
    {
        REQUIRE(f.PumpUntil([&] { return Export().RunCount() >= count && !Export().IsBusy() && f.ui.editor->Application().Jobs().IsIdle(); }));
        f.ui.Settle();
    }

    void WaitForIdle()
    {
        REQUIRE(f.PumpUntil([&] { return !Export().IsBusy() && f.ui.editor->Application().Jobs().IsIdle(); }));
        f.ui.Settle();
    }

    // Presses Export in the plan dialog and waits until `runsAfter` exports have run.
    void PressExport(RetroExportPlanDialog& dialog, std::size_t runsAfter)
    {
        REQUIRE(dialog.ExportButton() != nullptr);
        dialog.ExportButton()->Click();
        WaitForRuns(runsAfter);
    }

    std::string Text(const std::string& relative) const
    {
        std::ifstream in(Root() / relative, std::ios::binary);
        if (!in)
            return "<missing>";
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }
    bool Has(const std::string& relative) const { return fs::exists(Root() / relative); }

    std::shared_ptr<GDImage> Picture(const std::string& relative) const
    {
        std::expected<std::shared_ptr<GDImage>, Error> image = GDImage::DecodeFile(Root() / relative);
        REQUIRE_MESSAGE(image.has_value(), (image ? "" : image.error().ToString()));
        return *image;
    }

    UiMixFixture f;
    Destination* destination = nullptr;
    fs::path boxPicture;
};

bool HasLine(const std::vector<std::string>& lines, const std::string& part)
{
    for (const std::string& line : lines)
    {
        if (line.find(part) != std::string::npos)
            return true;
    }
    return false;
}

// The row of the dialog's table with this path (-1 when there is none).
int FindRowByPath(const RetroExportPlanDialog& dialog, const std::string& path)
{
    const RetroExportPlanTableModel& model = dialog.ItemsModel();
    for (int row = 0; row < model.RowCount(); ++row)
    {
        if (model.CellText(row, RetroExportPlanTableModel::PathColumn) == path)
            return row;
    }
    return -1;
}

std::string Cell(const RetroExportPlanDialog& dialog, int row, int column)
{
    return dialog.ItemsModel().CellText(row, column);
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

// The folder named by RETRO_SHOT_DIR (empty when it is not set): the screenshot case does nothing without it.
fs::path ShotFolder()
{
#ifdef _WIN32
    char* folder = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&folder, &length, "RETRO_SHOT_DIR") != 0 || folder == nullptr)
        return {};
    const fs::path result(folder);
    std::free(folder);
    return result;
#else
    const char* folder = std::getenv("RETRO_SHOT_DIR");
    return folder == nullptr ? fs::path() : fs::path(folder);
#endif
}

} // namespace

TEST_CASE("Export Data with media: the plan dialog counts published and composed pictures, the files and game list tags are written, a second export has nothing to do")
{
    MediaExportFixture m("UiExportMedia");
    TestLogCapture log;
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    const ExportPlanReport& report = dialog.Report();
    // one scraped file (Box for Mystic Quest) and two mix pictures (the fallback gives Zeta Quest a picture)
    CHECK(HasLine(report.lines, "Published media: 1 file(s) from the scrape, 2 mix picture(s) composed by the export"));
    CHECK(HasLine(report.lines, "ROMs and ROM sets: add 2 ("));
    CHECK(HasLine(report.lines, "Media: add 3 (about "));
    CHECK(HasLine(report.lines, "To write: about "));
    CHECK_FALSE(report.CancelIsDefault());
    CHECK(dialog.DefaultButton() == dialog.ExportButton());

    const int composed = FindRowByPath(dialog, "roms/snes/media/marquee/Mystic Quest.png");
    REQUIRE(composed >= 0);
    CHECK(Cell(dialog, composed, RetroExportPlanTableModel::KindColumn) == "mix picture");
    CHECK(Cell(dialog, composed, RetroExportPlanTableModel::DetailColumn) == "composed from the mix");
    CHECK(Cell(dialog, composed, RetroExportPlanTableModel::SizeColumn).starts_with("about "));
    CHECK(Cell(dialog, composed, RetroExportPlanTableModel::GameColumn) == "Mystic Quest");
    const int scraped = FindRowByPath(dialog, "roms/snes/media/box/Mystic Quest.png");
    REQUIRE(scraped >= 0);
    CHECK(Cell(dialog, scraped, RetroExportPlanTableModel::KindColumn) == "media");
    CHECK_FALSE(Cell(dialog, scraped, RetroExportPlanTableModel::SizeColumn).starts_with("about"));
    CHECK(FindRowByPath(dialog, "roms/snes/media/marquee/Zeta Quest.png") >= 0);
    CHECK(FindRowByPath(dialog, "roms/snes/media/box/Zeta Quest.png") < 0);
    // the dialog wrote nothing
    CHECK(CountFiles(m.Root()) == 0);

    m.PressExport(dialog, 1);
    const ExportRunResult& result = m.Export().LastResult();
    CHECK_FALSE(result.failed);
    CHECK(result.failures.empty());
    CHECK(result.added == 5);
    // the scraped picture is copied byte for byte; the mix pictures are PNGs of the canvas size (200 x 100)
    std::ifstream box(m.boxPicture, std::ios::binary);
    std::ostringstream boxBytes;
    boxBytes << box.rdbuf();
    CHECK(m.Text("roms/snes/media/box/Mystic Quest.png") == boxBytes.str());
    for (const char* game : {"Mystic Quest", "Zeta Quest"})
    {
        const std::shared_ptr<GDImage> image = m.Picture(std::string("roms/snes/media/marquee/") + game + ".png");
        CHECK(image->width == 200);
        CHECK(image->height == 100);
    }
    CHECK(m.Text("roms/snes/Mystic Quest.sfc") == "rom of Mystic Quest");
    const std::string list = m.Text("roms/snes/gamelist.xml");
    CHECK(list.find("<box>./media/box/Mystic Quest.png</box>") != std::string::npos);
    CHECK(list.find("<marquee>./media/marquee/Mystic Quest.png</marquee>") != std::string::npos);
    CHECK(list.find("<marquee>./media/marquee/Zeta Quest.png</marquee>") != std::string::npos);
    CHECK(list.find("media/box/Zeta Quest.png") == std::string::npos);

    // the Output panel: the plan with "about", the result with the real size
    CHECK(log.Count(LogLevel::Info, "Export Data to 'Device': plan: add 5 file(s) (about ") == 1);
    CHECK(log.Count(LogLevel::Info, "Export Data to 'Device': copied 5 file(s) (") == 1);

    // a second export has nothing to do, and still says nothing is estimated
    RetroExportPlanDialog& again = m.Plan(ExportMode::Everything);
    CHECK(again.Report().nothingToDo);
    CHECK(HasLine(again.Report().lines, "Nothing to do"));
    CHECK_FALSE(HasLine(again.Report().lines, "Published media"));
    REQUIRE(again.CloseButton() != nullptr);
    again.CloseButton()->Click();
    m.WaitForIdle();
    CHECK(m.Export().RunCount() == 1);
}

TEST_CASE("Export New Data after a layer changed replaces only the mix picture that is drawn from it")
{
    MediaExportFixture m("UiExportMediaChanged");
    m.PressExport(m.Plan(ExportMode::Everything), 1);
    const std::string boxBefore = m.Text("roms/snes/media/box/Mystic Quest.png");
    const std::shared_ptr<GDImage> before = m.Picture("roms/snes/media/marquee/Mystic Quest.png");
    const Color oldCorner = TestPixels::At(*before, 0, 0);
    CHECK(oldCorner.r == 20);

    TestValues::SetColor(*m.f.Find<MixLayer>(m.f.back), "FillColor", 60, 20, 20);
    m.f.ui.Settle();
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::ChangesOnly);
    const ExportPlanReport& report = dialog.Report();
    // Mystic Quest is drawn from the mix itself; Zeta Quest, which has no logo, from the fallback "Plain", which did not change
    CHECK(report.replaceCount == 1);
    CHECK(report.addCount == 0);
    CHECK(report.removeCount == 0);
    CHECK_FALSE(report.CancelIsDefault());
    CHECK(HasLine(report.lines, "Published media: 1 mix picture(s) composed by the export"));
    CHECK(HasLine(report.lines, "Media: add 0 (0 B), replace 1 (about "));
    const int row = FindRowByPath(dialog, "roms/snes/media/marquee/Mystic Quest.png");
    REQUIRE(row >= 0);
    CHECK(Cell(dialog, row, RetroExportPlanTableModel::ActionColumn) == "Replace");
    CHECK(Cell(dialog, row, RetroExportPlanTableModel::KindColumn) == "mix picture");
    CHECK(Cell(dialog, row, RetroExportPlanTableModel::DetailColumn) == "the mix or its pictures changed");
    CHECK(Cell(dialog, row, RetroExportPlanTableModel::SizeColumn).starts_with("about "));
    CHECK(FindRowByPath(dialog, "roms/snes/media/marquee/Zeta Quest.png") < 0);
    CHECK(FindRowByPath(dialog, "roms/snes/media/box/Mystic Quest.png") < 0);
    const std::string zetaBefore = m.Text("roms/snes/media/marquee/Zeta Quest.png");
    m.PressExport(dialog, 2);
    CHECK(m.Export().LastResult().replaced == 1);
    CHECK(m.Text("roms/snes/media/marquee/Zeta Quest.png") == zetaBefore);
    CHECK(m.Export().LastResult().added == 0);
    CHECK(m.Text("roms/snes/media/box/Mystic Quest.png") == boxBefore);
    const std::shared_ptr<GDImage> after = m.Picture("roms/snes/media/marquee/Mystic Quest.png");
    CHECK(after->width == 200);
    CHECK(TestPixels::At(*after, 0, 0).r == 60);
}

TEST_CASE("A duplicate output tag is a serious problem that names both configurations: Cancel is the default and Cancel writes nothing")
{
    MediaExportOptions options;
    options.duplicateTag = true;
    MediaExportFixture m("UiExportMediaDuplicate", options);
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    const ExportPlanReport& report = dialog.Report();
    CHECK(report.hasSeriousProblems);
    CHECK(report.CancelIsDefault());
    CHECK(dialog.DefaultButton() == dialog.CancelButton());
    CHECK(report.ProblemCount() == 1);
    bool found = false;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.action == ExportPlanRowAction::Problem && row.detail.find("'Box'") != std::string::npos && row.detail.find("'Box Two'") != std::string::npos &&
            row.detail.find("'box'") != std::string::npos)
            found = true;
    }
    CHECK(found);
    dialog.CancelButton()->Click();
    m.WaitForIdle();
    CHECK(CountFiles(m.Root()) == 0);
    CHECK(m.Export().RunCount() == 0);
}

TEST_CASE("A mix with no complete layout for a game gives a note at the end and no file; the note does not make Cancel the default")
{
    MediaExportOptions options;
    options.strictMix = true;
    MediaExportFixture m("UiExportMediaNote", options);
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    const ExportPlanReport& report = dialog.Report();
    CHECK(report.noteCount >= 1);
    CHECK(report.ProblemCount() == 0);
    CHECK_FALSE(report.hasSeriousProblems);
    CHECK_FALSE(report.CancelIsDefault());
    CHECK(dialog.DefaultButton() == dialog.ExportButton());
    CHECK(report.ProblemsHeadline().starts_with("No problems; "));
    // notes are the last rows (other notes, such as the one about BIOS files, may be among them)
    REQUIRE_FALSE(report.rows.empty());
    bool layoutNote = false;
    bool afterNote = false;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.action == ExportPlanRowAction::Note)
            afterNote = true;
        else
            CHECK_FALSE(afterNote);
        layoutNote = layoutNote || row.detail == "1 game(s) have no complete layout for Strict; nothing is published for them";
    }
    CHECK(layoutNote);
    CHECK(HasLine(report.lines, "Published media: 1 file(s) from the scrape, 3 mix picture(s) composed by the export"));

    m.PressExport(dialog, 1);
    CHECK_FALSE(m.Export().LastResult().failed);
    CHECK(m.Has("roms/snes/media/strict/Mystic Quest.png"));
    CHECK_FALSE(m.Has("roms/snes/media/strict/Zeta Quest.png"));
    CHECK(m.Has("roms/snes/media/marquee/Zeta Quest.png"));
}

TEST_CASE("Cancel in the plan dialog of an export with media writes nothing")
{
    MediaExportFixture m("UiExportMediaCancel");
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    REQUIRE(dialog.CancelButton() != nullptr);
    dialog.CancelButton()->Click();
    m.WaitForIdle();
    CHECK(CountFiles(m.Root()) == 0);
    CHECK(m.Export().RunCount() == 0);
}

TEST_CASE("The progress dialog shows 'Reading the project...' before the snapshot is built, and Cancel at that point ends the flow")
{
    MediaExportFixture m("UiExportMediaSnapshotWait");
    m.Export().Run(ExportMode::Everything);
    // nothing has run yet: the dialog is up with its first label, there is no plan and no plan dialog
    REQUIRE(m.f.extensions->Services().Jobs().Job() != nullptr);
    CHECK(m.f.extensions->Services().Jobs().Dialog() != nullptr);
    CHECK(m.f.extensions->Services().Jobs().Job()->Label() == ExportPlanJob::ReadingProjectLabel);
    CHECK(m.Export().PlanDialog() == nullptr);
    m.f.extensions->Services().Jobs().Dialog()->RequestCancel();
    m.WaitForIdle();
    CHECK(m.Export().PlanDialog() == nullptr);
    CHECK(CountFiles(m.Root()) == 0);

    // run to the end: the label changes when the plan is made on the worker
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    CHECK_FALSE(dialog.Report().nothingToDo);
    dialog.CancelButton()->Click();
    m.WaitForIdle();
}

TEST_CASE("[screenshot] the plan dialog with published and composed media" * doctest::skip(ShotFolder().empty()))
{
    MediaExportOptions options;
    options.strictMix = true;
    MediaExportFixture m("UiExportMediaShot", options);
    m.f.ui.editor->MainWindow().SetLogicalSize({1500.0f, 900.0f});
    RetroExportPlanDialog& dialog = m.Plan(ExportMode::Everything);
    dialog.LayoutNow();
    REQUIRE(dialog.SaveScreenshot(ShotFolder() / "exportplan_media.bmp").has_value());
    dialog.CancelButton()->Click();
    m.WaitForIdle();
}
