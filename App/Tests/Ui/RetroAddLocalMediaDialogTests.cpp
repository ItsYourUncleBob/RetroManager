// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>

#include "Data/Scraper/ScraperSystemMedia.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "Dialogs/GDEFileDialog.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Support/TestLogCapture.h"
#include "UiMediaFixture.h"
#include "Views/RetroAddLocalMediaDialog.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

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

int IndexOf(const RetroAddLocalMediaDialog& dialog, const std::string& name)
{
    for (std::size_t i = 0; i < dialog.TypeNames().size(); ++i)
        if (dialog.TypeNames()[i] == name)
            return static_cast<int>(i);
    return -1;
}

std::size_t MediaNodes(UiMediaFixture& m)
{
    return m.f.CountNodes<ScraperGameMedia>();
}

} // namespace

TEST_SUITE("RetroAddLocalMediaDialog")
{
    TEST_CASE("It lists only the media types the game has no node for, and the header button and the context menu open it")
    {
        UiMediaFixture m("UiAddLocalTypes");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.editor->Selection().Clear();
        m.f.ui.Settle();
        CHECK_FALSE(panel.AddLocalMediaButton()->IsEnabled()); // nothing is shown
        CHECK_FALSE(panel.CanAddLocalMedia());
        m.ScrapeMystic(); // a Box Front and a Clear Logo node now
        CHECK(panel.AddLocalMediaButton()->IsEnabled());

        GDEMenuModel model;
        panel.BuildMenuFor(0, model);
        const GDEMenuItem* entry = MenuItem(model, RetroMediaPanel::TagAddLocalMedia);
        REQUIRE(entry != nullptr);
        CHECK(entry->enabled);
        // It is placed after the two Use Local Image entries, before the two file entries every cell has.
        std::vector<int> order;
        for (const GDEMenuItem& item : model.Items())
            if (item.kind == GDEMenuItem::Kind::Custom)
                order.push_back(item.tag);
        CHECK(order == std::vector<int>{RetroMediaPanel::TagViewAlternatives, RetroMediaPanel::TagUseLocal, RetroMediaPanel::TagUseLocalPreferred,
                                        RetroMediaPanel::TagAddLocalMedia, RetroMediaPanel::TagOpen, RetroMediaPanel::TagShowInFolder, RetroMediaPanel::TagLock,
                                        RetroMediaPanel::TagUnlock, RetroMediaPanel::TagScrapeGame});

        panel.AddLocalMediaButton()->Clicked.Emit();
        RetroAddLocalMediaDialog* dialog = panel.AddLocalMediaDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Title() == "Add Local Media - Mystic Quest");
        const GameImageMediaType all = GameImageMediaType::Icon;
        CHECK(dialog->TypeNames().size() == static_cast<std::size_t>(all) + 1 - 2); // every type but the two the game has
        CHECK(IndexOf(*dialog, MediaTypeNames::Display(GameImageMediaType::BoxFront)) < 0);
        CHECK(IndexOf(*dialog, MediaTypeNames::Display(GameImageMediaType::ClearLogo)) < 0);
        CHECK(IndexOf(*dialog, MediaTypeNames::Display(GameImageMediaType::Screenshot)) >= 0);
        CHECK(dialog->TypeChooser()->ItemCount() == static_cast<int>(dialog->TypeNames().size()));
        CHECK(dialog->TypeChooser()->CurrentIndex() == 0);
        CHECK(dialog->AddMediaButton()->IsEnabled());
        CHECK_FALSE(dialog->PreferredBox()->IsChecked());
        // One at a time; the header button and the entry are off while it is open.
        CHECK_FALSE(panel.AddLocalMedia());
        CHECK_FALSE(panel.AddLocalMediaButton()->IsEnabled());
        dialog->CancelMediaButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
        CHECK(panel.AddLocalMediaButton()->IsEnabled());

        // The context menu entry opens it too.
        panel.ExecuteCustomItem("RetroMediaContext", RetroMediaPanel::TagAddLocalMedia);
        REQUIRE(panel.AddLocalMediaDialog() != nullptr);
        panel.AddLocalMediaDialog()->CancelMediaButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
    }

    TEST_CASE("Add makes a node in one undo step, the Media panel shows it, Undo removes it, and Make preferred pins the picture")
    {
        UiMediaFixture m("UiAddLocalAdd");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        const int cellsBefore = panel.Model().ItemCount();
        REQUIRE(panel.AddLocalMedia());
        RetroAddLocalMediaDialog* dialog = panel.AddLocalMediaDialog();
        REQUIRE(dialog != nullptr);
        const int shot = IndexOf(*dialog, MediaTypeNames::Display(GameImageMediaType::Screenshot));
        REQUIRE(shot >= 0);
        dialog->TypeChooser()->SetCurrentIndex(shot);
        const std::filesystem::path png = m.MakePng("shot.png", 44, 33);
        dialog->FileField()->SetText(png.generic_string());
        dialog->PreferredBox()->SetChecked(true);
        const std::size_t undoBefore = m.UndoCount();
        const std::size_t nodesBefore = MediaNodes(m);
        REQUIRE(dialog->Add());
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(MediaNodes(m) == nodesBefore + 1);
        CHECK(m.f.ui.editor->Stack().UndoText().find("Add Local Media") != std::string::npos);
        // The panel shows the new image (no slot has the type: a cell of its own).
        REQUIRE(panel.Model().ItemCount() == cellsBefore + 1);
        const MediaCell& cell = *panel.Model().CellAt(cellsBefore);
        CHECK(cell.kind == MediaCell::Kind::Orphan);
        CHECK(cell.label.find("Screenshot") != std::string::npos);
        CHECK(cell.sourceText == "Local");
        CHECK(std::filesystem::equivalent(cell.file, png));
        bool pinned = false;
        for (const auto& [id, record] : m.Cache().Records())
            pinned = pinned || (record.Source() == MediaSource::Local && record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::Screenshot)));
        CHECK(pinned);

        // The type is not offered any more.
        REQUIRE(panel.AddLocalMedia());
        CHECK(IndexOf(*panel.AddLocalMediaDialog(), MediaTypeNames::Display(GameImageMediaType::Screenshot)) < 0);
        panel.AddLocalMediaDialog()->CancelMediaButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));

        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(MediaNodes(m) == nodesBefore);
        CHECK(panel.Model().ItemCount() == cellsBefore);
    }

    TEST_CASE("An error is shown in the dialog, which stays open; the next try can succeed")
    {
        UiMediaFixture m("UiAddLocalErrors");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        REQUIRE(panel.AddLocalMedia());
        RetroAddLocalMediaDialog* dialog = panel.AddLocalMediaDialog();
        REQUIRE(dialog != nullptr);
        TestLogCapture log;
        const std::size_t undoBefore = m.UndoCount();
        const std::size_t nodesBefore = MediaNodes(m);

        // Nothing chosen yet.
        CHECK_FALSE(dialog->Add());
        CHECK(dialog->ErrorLabel()->Text() == "Choose an image file first");
        // A file that is not there.
        dialog->FileField()->SetText((m.f.ui.folder.Path() / "Local" / "missing.png").generic_string());
        CHECK_FALSE(dialog->Add());
        CHECK_FALSE(dialog->ErrorLabel()->Text().empty());
        // A file that is not an image.
        const std::filesystem::path text = m.f.ui.folder.Path() / "Local" / "notes.txt";
        std::filesystem::create_directories(text.parent_path());
        std::ofstream(text) << "not an image";
        dialog->FileField()->SetText(text.generic_string());
        CHECK_FALSE(dialog->Add());
        const std::string notImage = dialog->ErrorLabel()->Text();
        CHECK_FALSE(notImage.empty());
        // A file inside the scrape cache's own folders.
        const std::filesystem::path inside = m.f.data.cacheRoot / "LaunchBox" / "inside.png";
        std::filesystem::create_directories(inside.parent_path());
        const std::vector<std::byte> bytes = TestPng::Build(8, 8);
        std::ofstream(inside, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        dialog->FileField()->SetText(inside.generic_string());
        CHECK_FALSE(dialog->Add());
        CHECK(dialog->ErrorLabel()->Text() != notImage);

        CHECK(m.UndoCount() == undoBefore);
        CHECK(MediaNodes(m) == nodesBefore);
        CHECK(log.Count(LogLevel::Error, "Add Local Media") == 4);
        CHECK_FALSE(dialog->IsClosed());
        CHECK(panel.AddLocalMediaDialog() == dialog);

        // Typing clears the error; a good file is added in the same dialog.
        dialog->FileField()->TextChanged.Emit("x");
        CHECK(dialog->ErrorLabel()->Text().empty());
        dialog->FileField()->SetText(m.MakePng("good.png").generic_string());
        REQUIRE(dialog->Add());
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(MediaNodes(m) == nodesBefore + 1);
    }

    TEST_CASE("Browse fills the file field from the file dialog; a game with every type has nothing to add")
    {
        UiMediaFixture m("UiAddLocalBrowse");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        REQUIRE(panel.AddLocalMedia());
        RetroAddLocalMediaDialog* dialog = panel.AddLocalMediaDialog();
        const std::filesystem::path png = m.MakePng("browsed.png");
        GDEFileDialog::SetNativeDialogsEnabled(false);
        dialog->BrowseButton()->Clicked.Emit();
        REQUIRE(dialog->FileDialog() != nullptr);
        REQUIRE(dialog->FileDialog()->IsWaiting());
        CHECK(dialog->FileDialog()->Filters().size() == 2);
        GDEFileDialog::DeliverForTest(dialog->FileDialog()->Generation(), {png}, false);
        m.f.ui.editor->Application().ProcessPending();
        GDEFileDialog::SetNativeDialogsEnabled(true);
        CHECK(dialog->FileField()->Text() == png.generic_string());
        dialog->CancelMediaButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));

        // Add every type: the panel cannot add any more and the dialog says so.
        auto* game = dynamic_cast<RetroGame*>(&m.f.ui.Find(UiMediaFixture::MysticPath));
        REQUIRE(game != nullptr);
        for (const GameImageMediaType type : LocalMedia::MissingGameTypes(*game))
            REQUIRE(LocalMedia::AddGameMedia(*m.f.ui.document, m.f.ui.editor->Stack(), RetroSystemTableService::Table(), *game, type, png, false).has_value());
        m.f.ui.Settle();
        CHECK(LocalMedia::MissingGameTypes(*game).empty());
        CHECK_FALSE(panel.CanAddLocalMedia());
        CHECK_FALSE(panel.AddLocalMediaButton()->IsEnabled());
        CHECK_FALSE(panel.AddLocalMedia());
        RetroAddLocalMediaDialog direct(*m.f.ui.editor, game->Id(), false);
        CHECK(direct.TypeNames().empty());
        CHECK_FALSE(direct.AddMediaButton()->IsEnabled());
        CHECK_FALSE(direct.Add());
    }

    TEST_CASE("For a system the dialog offers the system image types and Add makes a system media node in one undo step")
    {
        UiMediaFixture m("UiAddLocalSystem");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select("Games/Systems/snes");
        REQUIRE(panel.CurrentMode() == RetroMediaPanel::Mode::System);
        REQUIRE(panel.AddLocalMedia());
        RetroAddLocalMediaDialog* dialog = panel.AddLocalMediaDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Title() == "Add Local Media - snes");
        CHECK(dialog->TypeNames().size() == static_cast<std::size_t>(SystemImageMediaType::SystemDefault3DCart) + 1);
        CHECK(IndexOf(*dialog, MediaTypeNames::Display(SystemImageMediaType::SystemLogo)) == 0);
        dialog->FileField()->SetText(m.MakePng("logo.png", 50, 20).generic_string());
        const std::size_t undoBefore = m.UndoCount();
        const std::size_t nodesBefore = m.f.CountNodes<ScraperSystemMedia>();
        REQUIRE(dialog->Add());
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(m.f.CountNodes<ScraperSystemMedia>() == nodesBefore + 1);
        REQUIRE(panel.AddLocalMedia());
        CHECK(IndexOf(*panel.AddLocalMediaDialog(), MediaTypeNames::Display(SystemImageMediaType::SystemLogo)) < 0);
        panel.AddLocalMediaDialog()->CancelMediaButton()->Clicked.Emit();
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(m.f.CountNodes<ScraperSystemMedia>() == nodesBefore);
    }

    TEST_CASE("While a job runs the panel cannot add local media, and closing the project closes the dialog")
    {
        UiMediaFixture m("UiAddLocalBusy");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        REQUIRE(m.f.Scrape().BeginExternalRun());
        CHECK_FALSE(panel.CanAddLocalMedia());
        CHECK_FALSE(panel.AddLocalMedia());
        GDEMenuModel model;
        panel.BuildMenuFor(0, model);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagAddLocalMedia)->enabled);
        m.f.Scrape().EndExternalRun();
        CHECK(panel.CanAddLocalMedia());

        REQUIRE(panel.AddLocalMedia());
        m.f.ui.editor->Documents().RequestClose();
        if (GDEMessageDialog* prompt = m.f.ui.editor->Documents().PromptDialog())
            prompt->Close(GDEDialogResult::Discard);
        m.f.ui.Settle();
        m.f.ui.document = nullptr;
        REQUIRE(m.f.PumpUntil([&] { return panel.AddLocalMediaDialog() == nullptr; }));
    }
}
