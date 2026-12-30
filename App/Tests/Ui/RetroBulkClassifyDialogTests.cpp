// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <format>

#include "Application/GDEWindow.h"
#include <fstream>

#include "Commands/GDECommandRegistry.h"
#include "Dialogs/GDEFileDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Foundation/GDEEvent.h"
#include "Rendering/GDEDrawListRecorder.h"
#include "Support/TestLogCapture.h"
#include "UiMediaFixture.h"
#include "Views/RetroBulkClassifyDialog.h"
#include "Views/RetroBulkClassifyGridView.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Mystic Quest, Zeta Quest, "Game 01" to "Game 28" and a game that is not included, in snes (30 included games: a page of 24 and a page of 6), and
// one game of nes. Two slots: Box and Logo. The project is opened and no image exists yet.
struct BulkFixture : UiMediaFixture
{
    explicit BulkFixture(const std::string& name) : UiMediaFixture(name, false)
    {
        for (int i = 1; i <= 28; ++i)
            f.data.AddGame(std::format("Game {:02}", i));
        f.data.AddGame("Hidden Game", nullptr, false);
        f.data.AddGame("Nes Game", f.data.nes);
        f.Open();
    }

    // Opens the dialog for the selected system (or the selected objects); the dialog is laid out.
    RetroBulkClassifyDialog& OpenFor(const std::string& path = "Games/Systems/snes")
    {
        f.ui.Select(path);
        REQUIRE(f.Scrape().CanBulkClassify());
        f.Scrape().BulkClassify();
        RetroBulkClassifyDialog* dialog = f.Scrape().BulkDialog();
        REQUIRE(dialog != nullptr);
        dialog->LayoutNow();
        return *dialog;
    }

    int ItemOfGame(RetroBulkClassifyDialog& dialog, const std::string& name)
    {
        for (int i = 0; i < dialog.Model().ItemCount(); ++i)
            if (dialog.Model().ItemAt(i)->cell.label.starts_with(name))
                return i;
        return -1;
    }

    // Gives a game a local image for the slot of the dialog (one undo step; it also locks the slot).
    void Image(RetroBulkClassifyDialog& dialog, const std::string& game, const std::string& file, int width = 20)
    {
        const int item = ItemOfGame(dialog, game);
        REQUIRE_MESSAGE(item >= 0, game);
        REQUIRE(dialog.UseLocalImageFile(item, MakePng(file, width, 10), false));
    }

    static std::vector<std::string> Names(RetroBulkClassifyDialog& dialog)
    {
        std::vector<std::string> names;
        for (int i = 0; i < dialog.Model().ItemCount(); ++i)
            names.push_back(dialog.Model().ItemAt(i)->cell.label);
        return names;
    }
};

const GDEMenuItem* MenuItem(const GDEMenuModel& model, int tag)
{
    for (const GDEMenuItem& item : model.Items())
        if (item.kind == GDEMenuItem::Kind::Custom && item.tag == tag)
            return &item;
    return nullptr;
}

void Key(RetroBulkClassifyDialog& dialog, GDEKey key)
{
    GDEKeyEvent event;
    event.key = key;
    dialog.Grid()->OnKeyDown(event);
}

} // namespace

TEST_SUITE("RetroBulkClassifyDialog")
{
    TEST_CASE("It lists the included games of the selected system in the project's order, 24 to a page, and pages with the buttons and the keys")
    {
        BulkFixture b("UiBulkPages");
        b.f.ui.editor->Selection().Clear();
        b.f.ui.Settle();
        CHECK_FALSE(b.f.Scrape().CanBulkClassify()); // nothing selected
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        CHECK(dialog.IsModal());
        CHECK(dialog.Title() == "Bulk Classify - snes");
        REQUIRE(dialog.Slots().size() == 2);
        CHECK(dialog.Slots()[0].name == "Box");
        CHECK(dialog.Slots()[1].name == "Logo");
        CHECK(dialog.SlotChooser()->ItemCount() == 2);
        CHECK(dialog.FilterChooser()->ItemCount() == 4);
        CHECK(dialog.FilterChooser()->ItemText(2) == "Has Alternatives");
        CHECK(dialog.CurrentFilter() == BulkClassifyFilter::All);
        // Mystic Quest, Zeta Quest and 28 games: the game that is not included and the nes game are not there.
        CHECK(dialog.Entries().size() == 30);
        CHECK(dialog.PageCount() == 2);
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 2, 30 games");
        REQUIRE(dialog.Model().ItemCount() == RetroBulkClassifyDialog::PageSize);
        const std::vector<std::string> first = BulkFixture::Names(dialog);
        CHECK(first[0] == "Mystic Quest");
        CHECK(first[1] == "Zeta Quest");
        CHECK(first[2] == "Game 01");
        CHECK(first[23] == "Game 22");
        for (const std::string& name : first)
            CHECK(name != "Hidden Game");
        CHECK_FALSE(dialog.PrevButton()->IsEnabled());
        CHECK(dialog.NextButton()->IsEnabled());
        // The cells are the Media panel's: missing, with the slot's priority.
        const RetroMediaCellLook look = dialog.Model().Look(0);
        CHECK(look.line1 == "Mystic Quest");
        CHECK(look.line2 == "Missing");
        CHECK(look.line2Warning);
        CHECK(look.line3 == "Priority: High");

        dialog.NextButton()->Clicked.Emit();
        CHECK(dialog.PageIndex() == 1);
        CHECK(dialog.PageLabel()->Text() == "Page 2 of 2, 30 games");
        REQUIRE(dialog.Model().ItemCount() == 6);
        CHECK(dialog.Model().ItemAt(0)->cell.label == "Game 23");
        CHECK(dialog.Model().ItemAt(5)->cell.label == "Game 28");
        CHECK(dialog.PrevButton()->IsEnabled());
        CHECK_FALSE(dialog.NextButton()->IsEnabled());
        Key(dialog, GDEKey::PageDown); // there is no next page
        CHECK(dialog.PageIndex() == 1);
        Key(dialog, GDEKey::PageUp);
        CHECK(dialog.PageIndex() == 0);
        Key(dialog, GDEKey::PageDown);
        CHECK(dialog.PageIndex() == 1);
        dialog.PrevButton()->Clicked.Emit();
        CHECK(dialog.PageIndex() == 0);
        dialog.GoToPage(9);
        CHECK(dialog.PageIndex() == 1);

        // Another slot starts again on the first page.
        dialog.SlotChooser()->SetCurrentIndex(1);
        CHECK(dialog.PageIndex() == 0);
        CHECK(dialog.CurrentSlotId() == dialog.Slots()[1].slotId);
        CHECK(dialog.Entries().size() == 30);
    }

    TEST_CASE("The selected games are listed as they are in the project's order, an excluded one too; a system and a game of it list each game once")
    {
        BulkFixture b("UiBulkSelection");
        b.f.ui.editor->Selection().Set({&b.f.ui.Find("Games/Systems/snes/Game 05"), &b.f.ui.Find("Games/Systems/snes/Hidden Game"), &b.f.ui.Find("Games/Systems/snes/Zeta Quest")});
        b.f.ui.Settle();
        REQUIRE(b.f.Scrape().CanBulkClassify());
        b.f.Scrape().BulkClassify();
        RetroBulkClassifyDialog* dialog = b.f.Scrape().BulkDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Title() == "Bulk Classify - 3 games");
        CHECK(BulkFixture::Names(*dialog) == std::vector<std::string>{"Zeta Quest", "Game 05", "Hidden Game"});
        CHECK(dialog->PageLabel()->Text() == "Page 1 of 1, 3 games");
        CHECK_FALSE(dialog->NextButton()->IsEnabled());
        CHECK_FALSE(b.f.Scrape().CanBulkClassify()); // one dialog at a time
        dialog->CloseButton()->Clicked.Emit();
        REQUIRE(b.f.PumpUntil([&] { return b.f.Scrape().BulkDialog() == nullptr; }));

        // A game and its system: the included games of the system, the game once.
        b.f.ui.editor->Selection().Set({&b.f.ui.Find("Games/Systems/snes"), &b.f.ui.Find("Games/Systems/snes/Game 05")});
        b.f.ui.Settle();
        b.f.Scrape().BulkClassify();
        dialog = b.f.Scrape().BulkDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Entries().size() == 30);
    }

    TEST_CASE("The filters: All, Missing, Has Alternatives and Not Locked; changing the slot or the filter starts again on the first page")
    {
        BulkFixture b("UiBulkFilters");
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        b.Image(dialog, "Game 03", "three.png");
        b.Image(dialog, "Game 05", "five.png");
        b.Image(dialog, "Game 07", "seven-a.png");
        b.Image(dialog, "Game 07", "seven-b.png", 24); // a second picture of the slot's type for this game: it has alternatives
        REQUIRE(dialog.SetLocked(b.ItemOfGame(dialog, "Game 05"), false));

        dialog.SetFilter(BulkClassifyFilter::All);
        CHECK(dialog.Entries().size() == 30);
        dialog.SetFilter(BulkClassifyFilter::Missing);
        CHECK(dialog.Entries().size() == 27);
        for (const UniqueId& id : dialog.Entries())
            CHECK(b.f.ui.document->Find(id)->Name() != "Game 03");
        dialog.SetFilter(BulkClassifyFilter::NotLocked);
        CHECK(dialog.Entries().size() == 28); // Game 03 and Game 07 are locked by the local image, Game 05 was unlocked
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 2, 28 games");
        dialog.SetFilter(BulkClassifyFilter::HasAlternatives);
        // Mystic Quest has pictures in the made-up LaunchBox data; Game 07 has two of its own.
        REQUIRE(dialog.Entries().size() == 2);
        CHECK(b.f.ui.document->Find(dialog.Entries()[0])->Name() == "Mystic Quest");
        CHECK(b.f.ui.document->Find(dialog.Entries()[1])->Name() == "Game 07");
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 1, 2 games");
        CHECK_FALSE(dialog.NextButton()->IsEnabled());

        // The slot starts again, on the first page.
        dialog.SetFilter(BulkClassifyFilter::Missing);
        dialog.GoToPage(1);
        CHECK(dialog.PageIndex() == 1);
        dialog.SetSlot(1);
        CHECK(dialog.PageIndex() == 0);
        CHECK(dialog.Entries().size() == 30); // the Logo slot has no image anywhere
        dialog.SetFilter(BulkClassifyFilter::HasAlternatives);
        // Nothing is shown for Logo anywhere, but the made-up LaunchBox data offers Mystic Quest one: the Alternatives dialog would list it, so it counts.
        REQUIRE(dialog.Entries().size() == 1);
        CHECK(b.f.ui.document->Find(dialog.Entries()[0])->Name() == "Mystic Quest");
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 1, 1 game");
        CHECK(dialog.Model().ItemCount() == 1);
    }

    TEST_CASE("A change keeps the page and updates the cell in place, and each change is one undo step on exactly one game")
    {
        BulkFixture b("UiBulkChange");
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        dialog.GoToPage(1);
        REQUIRE(dialog.PageIndex() == 1);
        const int item = b.ItemOfGame(dialog, "Game 25");
        REQUIRE(item >= 0);
        const std::filesystem::path png = b.MakePng("g25.png", 31, 17);
        const std::size_t undoBefore = b.UndoCount();
        const std::size_t nodesBefore = b.f.CountNodes<ScraperGameMedia>();
        REQUIRE(dialog.UseLocalImageFile(item, png, false));
        CHECK(b.UndoCount() == undoBefore + 1);
        CHECK(b.f.CountNodes<ScraperGameMedia>() == nodesBefore + 1);
        CHECK(dialog.PageIndex() == 1);
        CHECK(dialog.PageLabel()->Text() == "Page 2 of 2, 30 games");
        const RetroBulkClassifyModel::Item& cell = *dialog.Model().ItemAt(item);
        CHECK(cell.cell.resolved);
        CHECK(cell.cell.locked);
        CHECK(cell.cell.sourceText == "Local");
        CHECK(dialog.Model().Look(item).line3 == "31 x 17");
        CHECK(dialog.Model().Look(item).locked);
        int resolved = 0;
        for (int i = 0; i < dialog.Model().ItemCount(); ++i)
            resolved += dialog.Model().ItemAt(i)->cell.resolved ? 1 : 0;
        CHECK(resolved == 1); // only that game changed
        CHECK(b.f.ui.editor->Stack().UndoText().find("Use Local Image") != std::string::npos);
        CHECK(dialog.Grid()->SelectedItems().empty());

        // Unlock and lock: one step each.
        CHECK(dialog.CanUnlock(item));
        CHECK_FALSE(dialog.CanLock(item));
        REQUIRE(dialog.SetLocked(item, false));
        CHECK(b.UndoCount() == undoBefore + 2);
        CHECK_FALSE(dialog.Model().ItemAt(item)->cell.locked);
        CHECK(dialog.CanLock(item));
        REQUIRE(dialog.SetLocked(item, true));
        CHECK(b.UndoCount() == undoBefore + 3);
        CHECK(dialog.Model().ItemAt(item)->cell.locked);
        CHECK_FALSE(dialog.SetLocked(item, true)); // already locked
        CHECK(b.UndoCount() == undoBefore + 3);

        // Undo from outside: the cell follows and the page stays.
        b.f.ui.editor->Stack().Undo();
        b.f.ui.editor->Stack().Undo();
        b.f.ui.editor->Stack().Undo();
        b.f.ui.Settle();
        CHECK(dialog.PageIndex() == 1);
        CHECK(dialog.Model().ItemAt(item)->cell.IsMissing());
        CHECK(b.f.CountNodes<ScraperGameMedia>() == nodesBefore);

        // The Missing filter: the fixed game leaves the list, the page stays, the list gets shorter and the page moves back when it is empty.
        dialog.SetFilter(BulkClassifyFilter::Missing);
        dialog.GoToPage(1);
        REQUIRE(dialog.Model().ItemCount() == 6);
        REQUIRE(dialog.UseLocalImageFile(b.ItemOfGame(dialog, "Game 25"), png, false));
        CHECK(dialog.PageIndex() == 1);
        CHECK(dialog.Model().ItemCount() == 5);
        CHECK(dialog.PageLabel()->Text() == "Page 2 of 2, 29 games");
        for (const std::string name : {"Game 23", "Game 24", "Game 26", "Game 27", "Game 28"})
            b.Image(dialog, name, "again.png");
        CHECK(dialog.PageIndex() == 0); // the second page is gone
        CHECK(dialog.PageLabel()->Text() == "Page 1 of 1, 24 games");
    }

    TEST_CASE("Use Local Image through the file dialog, Make Preferred, a dropped file and a file that cannot be used")
    {
        BulkFixture b("UiBulkLocal");
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        const std::filesystem::path png = b.MakePng("pick.png", 30, 20);
        const std::size_t undoBefore = b.UndoCount();

        GDEFileDialog::SetNativeDialogsEnabled(false);
        dialog.UseLocalImage(3, true);
        REQUIRE(dialog.FileDialog() != nullptr);
        REQUIRE(dialog.FileDialog()->IsWaiting());
        GDEFileDialog::DeliverForTest(dialog.FileDialog()->Generation(), {png}, false);
        b.f.ui.editor->Application().ProcessPending();
        GDEFileDialog::SetNativeDialogsEnabled(true);
        CHECK(b.UndoCount() == undoBefore + 1);
        CHECK(dialog.Model().ItemAt(3)->cell.sourceText == "Local");
        bool pinned = false;
        for (const auto& [id, record] : b.Cache().Records())
            pinned = pinned || (record.Source() == MediaSource::Local && record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront)));
        CHECK(pinned);

        // A cancelled file dialog changes nothing.
        GDEFileDialog::SetNativeDialogsEnabled(false);
        dialog.UseLocalImage(4, false);
        GDEFileDialog::DeliverForTest(dialog.FileDialog()->Generation(), {}, true);
        b.f.ui.editor->Application().ProcessPending();
        GDEFileDialog::SetNativeDialogsEnabled(true);
        CHECK(b.UndoCount() == undoBefore + 1);

        // A file dropped on a cell is that game's image (the first image file of the drop); empty space and a text file change nothing.
        dialog.LayoutNow();
        b.f.ui.editor->Application().ProcessPending();
        dialog.LayoutNow();
        const std::filesystem::path text = b.f.ui.folder.Path() / "Local" / "readme.txt";
        std::ofstream(text) << "text";
        const GDERect cell = dialog.Grid()->ItemRect(5);
        const GDEPoint center = dialog.Grid()->MapToWindow({cell.x + cell.width * 0.5f, cell.y + cell.height * 0.5f});
        b.f.ui.editor->Application().InjectFileDrop(dialog, {text.generic_string(), png.generic_string()}, center);
        b.f.ui.editor->Application().ProcessPending();
        CHECK(b.UndoCount() == undoBefore + 2);
        CHECK(dialog.Model().ItemAt(5)->cell.sourceText == "Local");
        CHECK(dialog.Model().ItemAt(5)->cell.locked);
        CHECK(dialog.Model().ItemAt(6)->cell.IsMissing());
        const GDEPoint corner = dialog.PageLabel()->MapToWindow({1.0f, 1.0f});
        b.f.ui.editor->Application().InjectFileDrop(dialog, {png.generic_string()}, corner);
        b.f.ui.editor->Application().ProcessPending();
        CHECK(b.UndoCount() == undoBefore + 2);

        TestLogCapture log;
        const GDERect other = dialog.Grid()->ItemRect(6);
        b.f.ui.editor->Application().InjectFileDrop(dialog, {text.generic_string()}, dialog.Grid()->MapToWindow({other.x + 2.0f, other.y + 2.0f}));
        b.f.ui.editor->Application().ProcessPending();
        CHECK(b.UndoCount() == undoBefore + 2);
        CHECK(log.Count(LogLevel::Error, "Use Local Image") == 1);
        REQUIRE(dialog.MessageDialog() != nullptr);
        CHECK_FALSE(dialog.LastError().empty());
        CHECK_FALSE(dialog.UseLocalImageFile(7, b.f.ui.folder.Path() / "Local" / "missing.png", false));
        CHECK(b.UndoCount() == undoBefore + 2);
        CHECK(log.Count(LogLevel::Error, "Use Local Image") == 2);
    }

    TEST_CASE("The context menu, and while a job runs nothing that changes the project is possible")
    {
        BulkFixture b("UiBulkMenu");
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        GDEMenuModel model;
        dialog.BuildMenuFor(0, model);
        CHECK(MenuItem(model, RetroBulkClassifyDialog::TagViewAlternatives)->enabled);
        CHECK(MenuItem(model, RetroBulkClassifyDialog::TagUseLocal)->enabled);
        CHECK(MenuItem(model, RetroBulkClassifyDialog::TagUseLocalPreferred)->enabled);
        CHECK_FALSE(MenuItem(model, RetroBulkClassifyDialog::TagLock)->enabled); // no node to lock yet
        CHECK_FALSE(MenuItem(model, RetroBulkClassifyDialog::TagUnlock)->enabled);
        b.Image(dialog, "Mystic Quest", "m.png");
        model = GDEMenuModel();
        dialog.BuildMenuFor(0, model);
        CHECK_FALSE(MenuItem(model, RetroBulkClassifyDialog::TagLock)->enabled);
        CHECK(MenuItem(model, RetroBulkClassifyDialog::TagUnlock)->enabled);
        model = GDEMenuModel();
        dialog.BuildMenuFor(99, model);
        for (const int tag : {RetroBulkClassifyDialog::TagViewAlternatives, RetroBulkClassifyDialog::TagUseLocal, RetroBulkClassifyDialog::TagUseLocalPreferred,
                              RetroBulkClassifyDialog::TagLock, RetroBulkClassifyDialog::TagUnlock})
            CHECK_FALSE(MenuItem(model, tag)->enabled);

        // Something else works on the scrape cache: looking at alternatives stays possible, changing does not.
        REQUIRE(b.f.Scrape().BeginExternalRun());
        model = GDEMenuModel();
        dialog.BuildMenuFor(0, model);
        CHECK(MenuItem(model, RetroBulkClassifyDialog::TagViewAlternatives)->enabled);
        CHECK_FALSE(MenuItem(model, RetroBulkClassifyDialog::TagUseLocal)->enabled);
        CHECK_FALSE(MenuItem(model, RetroBulkClassifyDialog::TagUnlock)->enabled);
        const std::size_t undoBefore = b.UndoCount();
        TestLogCapture log;
        CHECK_FALSE(dialog.UseLocalImageFile(1, b.MakePng("busy.png"), false));
        CHECK_FALSE(dialog.SetLocked(0, false));
        CHECK(b.UndoCount() == undoBefore);
        CHECK(log.Count(LogLevel::Error, "A job is running") == 1);
        b.f.Scrape().EndExternalRun();
        CHECK(dialog.SetLocked(0, false));
    }

    TEST_CASE("A double click opens the Alternatives dialog of that game's slot over this dialog, and a choice there changes that game only")
    {
        BulkFixture b("UiBulkAlternatives");
        b.ScrapeMystic();
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        REQUIRE(dialog.Model().ItemAt(0)->cell.resolved);
        CHECK(dialog.Model().Look(0).alternatives);
        const std::size_t undoBefore = b.UndoCount();
        dialog.Grid()->ItemActivated.Emit(0); // a double click
        RetroAlternativesDialog* alternatives = dialog.AlternativesDialog();
        REQUIRE(alternatives != nullptr);
        CHECK(alternatives->Title().find("Mystic Quest") != std::string::npos);
        CHECK(alternatives->IsModal());
        CHECK(dialog.HasModalChild());
        CHECK(alternatives->ParentWindow() == &dialog);
        CHECK(b.f.ui.editor->MainWindow().ModalChild() == &dialog);
        CHECK_FALSE(dialog.ViewAlternatives(1)); // one at a time
        CHECK_FALSE(dialog.CanUseLocalImage(1));
        REQUIRE(b.f.PumpUntil([&] { return !alternatives->IsSearching(); }));
        REQUIRE(alternatives->Model().ItemCount() > 1);
        int other = -1;
        for (int i = 0; i < alternatives->Model().ItemCount(); ++i)
            if (!alternatives->Model().EntryAt(i)->isCurrent)
                other = i;
        REQUIRE(other >= 0);
        const std::string chosen = alternatives->Model().EntryAt(other)->record.storageLocation.text;
        REQUIRE(b.f.WaitUntilIdle());
        REQUIRE(alternatives->SelectItem(other, false));
        REQUIRE(b.f.PumpUntil([&] { return dialog.AlternativesDialog() == nullptr; }));
        CHECK(b.UndoCount() == undoBefore + 1);
        CHECK(dialog.Model().ItemAt(0)->cell.locked);
        CHECK(dialog.Model().ItemAt(0)->cell.file.generic_string().find(std::filesystem::path(chosen).filename().generic_string()) != std::string::npos);
        CHECK(dialog.Model().ItemAt(1)->cell.IsMissing());
        CHECK(dialog.PageIndex() == 0);
        CHECK_FALSE(dialog.HasModalChild());

        // Closing it without a choice changes nothing; the context menu entry opens it too.
        REQUIRE(dialog.ViewAlternatives(0));
        REQUIRE(dialog.AlternativesDialog() != nullptr);
        dialog.AlternativesDialog()->RequestClose();
        REQUIRE(b.f.PumpUntil([&] { return dialog.AlternativesDialog() == nullptr; }));
        CHECK(b.UndoCount() == undoBefore + 1);
    }

    TEST_CASE("Only the visible page asks for thumbnails, and the cells are painted with the game names")
    {
        BulkFixture b("UiBulkPaint");
        RetroBulkClassifyDialog& dialog = b.OpenFor();
        b.Image(dialog, "Game 01", "a.png");
        b.Image(dialog, "Game 02", "b.png");
        dialog.GoToPage(1);
        b.Image(dialog, "Game 28", "c.png"); // on the second page
        dialog.GoToPage(0);
        CHECK(dialog.Thumbnails().PendingCount() + dialog.Thumbnails().ReadyCount() == 0);
        dialog.SetLogicalSize({1120.0f, 3000.0f});
        dialog.LayoutNow();
        const auto recording = [&] {
            GDEDrawList list;
            dialog.BuildDrawList(list);
            return GDEDrawListRecorder::Record(list);
        };
        std::string text = recording();
        CHECK(text.find("Game 01") != std::string::npos);
        CHECK(text.find("Missing") != std::string::npos);
        CHECK(text.find("Page 1 of 2, 30 games") != std::string::npos);
        REQUIRE(b.f.PumpUntil([&] { return dialog.Thumbnails().ReadyCount() == 2; }));
        CHECK(dialog.Thumbnails().ReadyCount() == 2); // the picture of the second page was not asked for
        CHECK(text.find("Game 28") == std::string::npos);
        dialog.GoToPage(1);
        dialog.LayoutNow();
        text = recording();
        CHECK(text.find("Game 28") != std::string::npos);
        REQUIRE(b.f.PumpUntil([&] { return dialog.Thumbnails().ReadyCount() == 3; }));
    }

    TEST_CASE("It is off without a project that has a cache folder, a selection, and while a job runs; closing the project closes it")
    {
        {
            UiScrapeFixture noCache("UiBulkNoCache");
            noCache.data.AddGame("Mystic Quest");
            noCache.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
            noCache.Open(false);
            noCache.ui.Select("Games/Systems/snes");
            CHECK_FALSE(noCache.Scrape().CanBulkClassify());
            noCache.Scrape().BulkClassify();
            CHECK(noCache.Scrape().BulkDialog() == nullptr);
        }
        BulkFixture b("UiBulkGates");
        b.f.ui.Select("Games/Systems/snes");
        CHECK(b.f.Scrape().CanBulkClassify());
        b.f.gated.Gate("ssuserInfos", 0);
        b.f.ui.Select("Games/Systems/snes/Zeta Quest");
        b.f.Scrape().ScrapeGame();
        REQUIRE(b.f.PumpUntil([&] { return b.f.gated.Waiting() > 0; }));
        b.f.ui.Select("Games/Systems/snes");
        CHECK_FALSE(b.f.Scrape().CanBulkClassify());
        const GDECommand* command = b.f.ui.editor->Application().Commands().Find(std::string(RetroScrapeCommands::BulkClassifyId));
        REQUIRE(command != nullptr);
        CHECK_FALSE(command->IsEnabled());
        b.f.gated.Release();
        REQUIRE(b.f.WaitForRuns(1));
        CHECK(command->IsEnabled());
        (void)b.OpenFor();
        CHECK_FALSE(command->IsEnabled());
        b.f.ui.editor->Documents().RequestClose();
        if (GDEMessageDialog* prompt = b.f.ui.editor->Documents().PromptDialog())
            prompt->Close(GDEDialogResult::Discard);
        b.f.ui.Settle();
        b.f.ui.document = nullptr;
        REQUIRE(b.f.PumpUntil([&] { return b.f.Scrape().BulkDialog() == nullptr; }));
    }
}
