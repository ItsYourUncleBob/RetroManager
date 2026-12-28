// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>

#include "Data/Mix/MixData.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Dialogs/GDEFileDialog.h"
#include "Rendering/GDEDrawListRecorder.h"
#include "Dialogs/GDEMessageDialog.h"
#include "EnumTypeHandler.h"
#include "GDRegistry.h"
#include "GDSetPropertyCommand.h"
#include "JsonValue.h"
#include "Application/GDEUserSettings.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "Views/RetroGamesTablePanel.h"
#include "Support/TestValues.h"
#include "UiMediaFixture.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDESlider.h"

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

} // namespace

TEST_SUITE("RetroMediaPanel")
{
    TEST_CASE("The Media panel is a fixed tab beside Games and shows an explanation until a game or a system is selected")
    {
        UiMediaFixture m("UiMediaTab");
        REQUIRE(m.f.ui.editor->Layout().FindPanel(RetroMediaPanel::PanelId) != nullptr);
        REQUIRE(m.f.ui.editor->Layout().FindPanel(RetroGamesTablePanel::PanelId) != nullptr);
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.editor->Selection().Clear();
        m.f.ui.Settle();
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::None);
        CHECK(panel.Model().ItemCount() == 0);
        CHECK(panel.EmptyLabel()->IsVisible());
        CHECK_FALSE(panel.Grid()->IsVisible());
        CHECK(panel.EmptyLabel()->Text().find("Select a game or a system") != std::string::npos);
    }

    TEST_CASE("It follows the selected game or system, keeps what it shows for anything else, and empties when nothing is selected")
    {
        UiMediaFixture m("UiMediaFollow");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::Game);
        CHECK(panel.HeaderLabel()->Text() == "Mystic Quest (snes)");
        REQUIRE(panel.Model().ItemCount() == 2);
        CHECK(panel.Model().CellAt(0)->label == "Box");
        CHECK(panel.Model().CellAt(1)->label == "Logo");
        CHECK(panel.Grid()->IsVisible());
        CHECK_FALSE(panel.EmptyLabel()->IsVisible());

        m.f.ui.Select("Games/Systems/snes/Zeta Quest");
        CHECK(panel.HeaderLabel()->Text() == "Zeta Quest (snes)");

        // A system: its own media slots (the project configures none, so the panel says so).
        m.f.ui.Select("Games/Systems/snes");
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::System);
        CHECK(panel.HeaderLabel()->Text() == "snes: system media");
        CHECK(panel.Model().ItemCount() == 0);
        CHECK(panel.EmptyLabel()->Text().find("no system media") != std::string::npos);

        m.f.ui.Select(UiMediaFixture::MysticPath);
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::Game);
        // Something else (the Games container): the panel keeps the game.
        m.f.ui.Select("Games");
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::Game);
        CHECK(panel.HeaderLabel()->Text() == "Mystic Quest (snes)");
        CHECK(panel.Model().ItemCount() == 2);

        m.f.ui.editor->Selection().Clear();
        m.f.ui.Settle();
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::None);
        CHECK(panel.EmptyLabel()->IsVisible());
    }

    TEST_CASE("Cells are missing before a scrape, resolved after it, missing again after undo, and the panel follows a scraped node of the game")
    {
        UiMediaFixture m("UiMediaScrape");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        for (int i = 0; i < panel.Model().ItemCount(); ++i)
        {
            const MediaCell& cell = *panel.Model().CellAt(i);
            CHECK(cell.IsMissing());
            CHECK(cell.priorityText == "Priority: High");
            const RetroMediaCellLook look = panel.Model().Look(i);
            CHECK(look.line2 == "Missing");
            CHECK(look.line2Warning);
            CHECK(look.line3 == "Priority: High");
            CHECK(look.file.empty());
            CHECK(look.placeholder == "No Image");
        }

        const std::size_t undoBefore = m.UndoCount();
        m.ScrapeMystic();
        CHECK(m.UndoCount() == undoBefore + 1);
        for (int i = 0; i < panel.Model().ItemCount(); ++i)
        {
            const MediaCell& cell = *panel.Model().CellAt(i);
            CHECK(cell.resolved);
            CHECK_FALSE(cell.locked);
            const RetroMediaCellLook look = panel.Model().Look(i);
            CHECK(look.line2.starts_with("LaunchBox"));
            CHECK_FALSE(look.line2Warning);
            CHECK_FALSE(look.file.empty());
            CHECK(look.line3.find(" x ") != std::string::npos); // the pixel size
        }

        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(panel.Model().CellAt(0)->IsMissing());
        m.f.ui.editor->Stack().Redo();
        m.f.ui.Settle();
        CHECK(panel.Model().CellAt(0)->resolved);
    }

    TEST_CASE("Selecting a cell selects its node in the editor and the panel stays on the game")
    {
        UiMediaFixture m("UiMediaCellSelect");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        const UniqueId game = panel.TargetId();
        panel.Grid()->SetCurrentItem(1);
        m.f.ui.Settle();
        REQUIRE(m.f.ui.editor->Selection().Objects().size() == 1);
        auto* node = dynamic_cast<ScraperGameMedia*>(m.f.ui.editor->Selection().Objects().front());
        REQUIRE(node != nullptr);
        CHECK(node->Id() == panel.Model().CellAt(1)->nodeId);
        CHECK(panel.CurrentMode() == RetroMediaPanel::Mode::Game);
        CHECK(panel.TargetId() == game);
        CHECK(panel.Model().ItemCount() == 2);
        // The selected cell stays selected through a refresh.
        panel.Refresh();
        CHECK(panel.Grid()->SelectedItems() == std::vector<int>{1});

        // Selecting the game's node from outside shows the game as well.
        m.f.ui.Select("Games/Systems/snes/Zeta Quest");
        CHECK(panel.TargetId() != game);
        m.f.ui.editor->Selection().Set({node});
        m.f.ui.Settle();
        CHECK(panel.TargetId() == game);
    }

    TEST_CASE("A node of another type fills the slot as 'Slot > Type', an unplugged node is an orphan, a mix source is shown and never counts as missing")
    {
        UiMediaFixture m("UiMediaKinds", false);
        // A mix whose layer draws a "Mix Logo" source (no node exists for it).
        ScraperData* scraper = nullptr;
        for (const auto& child : m.f.data.project.Document().Root()->Children())
            if (auto* found = dynamic_cast<ScraperData*>(child.get()))
                scraper = found;
        REQUIRE(scraper != nullptr);
        MixData* mixData = nullptr;
        for (const auto& child : scraper->Children())
            if (auto* found = dynamic_cast<MixData*>(child.get()))
                mixData = found;
        REQUIRE(mixData != nullptr);
        MixMediaSources* sources = nullptr;
        for (const auto& child : mixData->Children())
            if (auto* found = dynamic_cast<MixMediaSources*>(child.get()))
                sources = found;
        REQUIRE(sources != nullptr);
        auto source = GDRegistry::Instance().Create<MixGameMediaSource>(CreateMode::New);
        source->SetName("Mix Logo");
        source->SetMediaType(GameImageMediaType::Marquee);
        MixGameMediaSource* sourceRaw = source.get();
        REQUIRE(sources->AddChild(std::move(source)).has_value());
        auto mix = GDRegistry::Instance().Create<MixImage>(CreateMode::New);
        mix->SetName("Marquee Mix");
        MixImage* mixRaw = mix.get();
        REQUIRE(mixData->AddChild(std::move(mix)).has_value());
        auto layer = GDRegistry::Instance().Create<MixLayer>(CreateMode::New);
        layer->SetName("Layer");
        MixLayer* layerRaw = layer.get();
        REQUIRE(mixRaw->AddChild(std::move(layer)).has_value());
        TestValues::SetReference(*layerRaw, "MediaConfig", *sourceRaw);
        auto mixConfig = GDRegistry::Instance().Create<ScraperGameMixConfig>(CreateMode::New);
        mixConfig->SetName("Marquee Mix Config");
        ScraperGameMixConfig* mixConfigRaw = mixConfig.get();
        REQUIRE(m.f.data.gameConfig->AddChild(std::move(mixConfig)).has_value());
        TestValues::SetReference(*mixConfigRaw, "Mix", *mixRaw);
        m.f.Open();

        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        // The slots, the mix input, and (since step 6) the cell of the mix configuration "Marquee Mix Config" that applies to the system.
        REQUIRE(panel.Model().ItemCount() == 4);
        const int configItem = m.ItemOf("Marquee Mix Config (mix: Marquee Mix)");
        REQUIRE(configItem >= 0);
        CHECK(panel.Model().CellAt(configItem)->kind == MediaCell::Kind::Mix);
        // A mix input says what it is: the source's name and the mix that uses it; the tooltip names the real class.
        const int mixItem = m.ItemOf("Mix Logo (input of Marquee Mix)");
        REQUIRE(mixItem >= 0);
        const MediaCell& mixCell = *panel.Model().CellAt(mixItem);
        CHECK(mixCell.isMix);
        CHECK(mixCell.priorityText.empty());
        CHECK(mixCell.toolTip == "Mix Logo is a MixGameMediaSource: an input of Marquee Mix.");
        CHECK(panel.Model().ToolTipOfItem(mixItem) == mixCell.toolTip);
        CHECK(panel.Model().ToolTipOfItem(m.ItemOf("Logo")).empty());

        // The Logo node becomes a Marquee: "Logo > Marquee".
        ScraperGameMedia* logo = m.NodeOf("Logo");
        REQUIRE(logo != nullptr);
        logo->SetMediaType(GameImageMediaType::Marquee);
        panel.Refresh();
        CHECK(m.ItemOf("Logo > Marquee") >= 0);
        // Unplugged, it is an orphan and its slot is missing.
        logo->SetConfigRefRef(ObjectRef());
        panel.Refresh();
        const int orphan = m.ItemOf("Marquee (no slot)");
        REQUIRE(orphan >= 0);
        CHECK(panel.Model().CellAt(orphan)->kind == MediaCell::Kind::Orphan);
        CHECK(panel.Model().CellAt(m.ItemOf("Logo"))->IsMissing());
    }

    TEST_CASE("A resolved image that no longer fits the slot's configuration gets a warning mark and a tooltip, and the slot is not missing")
    {
        UiMediaFixture m("UiMediaMismatch");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        const int box = m.ItemOf("Box");
        REQUIRE(box >= 0);
        CHECK_FALSE(panel.Model().Look(box).configMismatch);
        CHECK(panel.Model().ToolTipOfItem(box).empty());
        const UniqueId slotId = panel.Model().CellAt(box)->slotId;

        // The Box slot now allows ScreenScraper only; its LaunchBox image stays in place and is marked.
        GDObject* slot = m.f.ui.document->Find(slotId);
        REQUIRE(slot != nullptr);
        const DDProperty* property = slot->FindProperty("Source");
        REQUIRE(property != nullptr);
        const auto* handler = dynamic_cast<const EnumTypeHandler*>(property->Handler());
        REQUIRE(handler != nullptr);
        auto command = GDSetPropertyCommand::Create(*slot, "Source", Value(*property->Handler(), *handler->ValueOf("ScreenScraperOnly")));
        REQUIRE(command.has_value());
        m.f.ui.editor->Stack().Execute(std::move(*command));
        panel.Refresh();
        m.f.ui.Settle();
        const MediaCell& cell = *panel.Model().CellAt(box);
        CHECK(cell.resolved);
        CHECK_FALSE(cell.IsMissing());
        CHECK_FALSE(cell.fitsConfig);
        CHECK(panel.Model().Look(box).configMismatch);
        CHECK(panel.Model().Look(box).line2.starts_with("LaunchBox"));
        const std::string tip = "Does not match the configuration: source LaunchBox no longer allowed. Scrape to replace or clear it.";
        CHECK(panel.Model().ToolTipOfItem(box) == tip);
        // The grid shows it for the cell under the pointer (the panel is not laid out in a window here: give the grid a size).
        panel.Grid()->SetGeometry({0.0f, 0.0f, 800.0f, 600.0f});
        const GDERect rect = panel.Grid()->ItemRect(box);
        GDERect region;
        CHECK(panel.Grid()->ToolTipAt({rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f}, region) == tip);
        CHECK(region.width == rect.width);
        CHECK_FALSE(panel.Model().Look(m.ItemOf("Logo")).configMismatch);
    }

    TEST_CASE("A slot narrowed to a source with no image is cleared by Scrape Game: the cell is Missing, the tree gets its badge, and one undo brings the image back")
    {
        UiMediaFixture m("UiMediaCleared");
        RetroMediaPanel& panel = m.Panel();
        const char* zeta = "Games/Systems/snes/Zeta Quest";
        GDEProjectTreeModel& tree = m.f.ui.editor->ProjectTree()->Model();
        const auto tip = [&]() { return tree.NodeToolTip(tree.NodeFor(&m.f.ui.Find(zeta))); };
        const auto scrapeZeta = [&]() {
            m.f.ui.Select(zeta);
            const std::size_t runs = m.f.Scrape().RunCount();
            m.f.Scrape().ScrapeGame();
            REQUIRE(m.f.WaitForRuns(runs + 1));
        };
        // Zeta Quest is not in the made-up LaunchBox data; ScreenScraper has a box for it (and no logo: that slot stays missing).
        m.f.ui.Select(zeta);
        const int box = m.ItemOf("Box");
        REQUIRE(box >= 0);
        const UniqueId slotId = panel.Model().CellAt(box)->slotId;
        GDObject* slot = m.f.ui.document->Find(slotId);
        REQUIRE(slot != nullptr);
        const auto setSource = [&](const char* entry) {
            const DDProperty* property = slot->FindProperty("Source");
            REQUIRE(property != nullptr);
            const auto* handler = dynamic_cast<const EnumTypeHandler*>(property->Handler());
            REQUIRE(handler != nullptr);
            auto command = GDSetPropertyCommand::Create(*slot, "Source", Value(*property->Handler(), *handler->ValueOf(entry)));
            REQUIRE(command.has_value());
            m.f.ui.editor->Stack().Execute(std::move(*command));
        };
        setSource("ScreenScraperOnly");
        scrapeZeta();
        REQUIRE(panel.Model().CellAt(m.ItemOf("Box"))->resolved);
        CHECK(tip().find("Box (") == std::string::npos);

        // The user's steps: the box is set to LaunchBox only, and the game is scraped again.
        setSource("LaunchBoxOnly");
        const std::size_t undoBefore = m.UndoCount();
        scrapeZeta();
        CHECK(m.f.Scrape().LastStatus().find("1 cleared") != std::string::npos);
        CHECK(m.f.Scrape().LastStatus().find("nothing to scrape") == std::string::npos);
        CHECK(m.f.Scrape().LastLogText().find("cleared: Zeta Quest [snes], Box: cleared, source ScreenScraper no longer allowed and LaunchBox has no image") != std::string::npos);
        CHECK(m.UndoCount() == undoBefore + 1);
        const MediaCell& cell = *panel.Model().CellAt(m.ItemOf("Box"));
        CHECK(cell.IsMissing());
        CHECK(panel.Model().Look(m.ItemOf("Box")).line2 == "Missing");
        CHECK(tip().find("Box (High)") != std::string::npos);

        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(panel.Model().CellAt(m.ItemOf("Box"))->resolved);
        CHECK_FALSE(panel.Model().CellAt(m.ItemOf("Box"))->IsMissing());
        CHECK(tip().find("Box (") == std::string::npos);
    }

    TEST_CASE("The thumbnail size is remembered in the settings next to the other view state")
    {
        UiMediaFixture m("UiMediaSize");
        RetroMediaPanel& panel = m.Panel();
        CHECK(panel.Model().CellWidth() == RetroMediaPanel::DefaultCellWidth);
        m.f.extensions->ToggleHideExcluded();
        panel.SetCellWidth(224);
        CHECK(panel.Model().CellWidth() == 224);
        CHECK(panel.SizeSlider()->Value() == 224.0);
        const JsonValue* section = m.f.ui.editor->Settings().FindSection(RetroEditorExtensions::SettingsSection);
        REQUIRE(section != nullptr);
        REQUIRE(section->Find("mediaCellWidth") != nullptr);
        CHECK(section->Find("mediaCellWidth")->ToInt64() == 224);
        REQUIRE(section->Find("hideExcluded") != nullptr); // the other key is kept
        CHECK(section->Find("hideExcluded")->AsBool());
        panel.SetCellWidth(5000);
        CHECK(panel.Model().CellWidth() == RetroMediaPanel::MaxCellWidth);
        panel.SetCellWidth(1);
        CHECK(panel.Model().CellWidth() == RetroMediaPanel::MinCellWidth);
        panel.SetCellWidth(192);

        // A panel made later starts at the remembered size.
        RetroMediaPanel later(*m.f.ui.editor, m.f.Scrape());
        CHECK(later.Model().CellWidth() == 192);
        CHECK(later.Model().CellSize().width == 192.0f);
    }

    TEST_CASE("The context menu: which entries are enabled for a missing, a resolved and a locked cell, and while a job runs")
    {
        UiMediaFixture m("UiMediaMenu");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        GDEMenuModel model;
        panel.BuildMenuFor(0, model);
        // Nothing scraped: alternatives and local images are possible, there is no node to lock.
        CHECK(MenuItem(model, RetroMediaPanel::TagViewAlternatives)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagUseLocal)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagUseLocalPreferred)->enabled);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagLock)->enabled);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagUnlock)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagScrapeGame)->enabled);

        m.ScrapeMystic();
        model = GDEMenuModel();
        panel.BuildMenuFor(0, model);
        CHECK(MenuItem(model, RetroMediaPanel::TagLock)->enabled);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagUnlock)->enabled);
        REQUIRE(panel.SetLocked(0, true));
        model = GDEMenuModel();
        panel.BuildMenuFor(0, model);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagLock)->enabled);
        CHECK(MenuItem(model, RetroMediaPanel::TagUnlock)->enabled);

        // No such cell: everything is off.
        model = GDEMenuModel();
        panel.BuildMenuFor(7, model);
        for (const int tag : {RetroMediaPanel::TagViewAlternatives, RetroMediaPanel::TagUseLocal, RetroMediaPanel::TagUseLocalPreferred, RetroMediaPanel::TagLock,
                              RetroMediaPanel::TagUnlock})
            CHECK_FALSE(MenuItem(model, tag)->enabled);

        // While a job runs the entries that change the project or the cache are off; looking at alternatives stays possible.
        m.f.gated.Gate("ssuserInfos", 0);
        m.f.ui.Select("Games/Systems/snes/Zeta Quest");
        m.f.Scrape().ScrapeGame();
        REQUIRE(m.f.PumpUntil([&] { return m.f.gated.Waiting() > 0; }));
        model = GDEMenuModel();
        panel.BuildMenuFor(0, model);
        CHECK(MenuItem(model, RetroMediaPanel::TagViewAlternatives)->enabled);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagUseLocal)->enabled);
        CHECK_FALSE(MenuItem(model, RetroMediaPanel::TagScrapeGame)->enabled);
        m.f.gated.Release();
        REQUIRE(m.f.WaitForRuns(2));
    }

    TEST_CASE("Use Local Image through a path is one undo step that locks the slot, and the file dialog flow ends in the same place")
    {
        UiMediaFixture m("UiMediaLocal");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        const std::filesystem::path png = m.MakePng("mine.png", 30, 20);
        const std::size_t undoBefore = m.UndoCount();
        REQUIRE(panel.UseLocalImageFile(0, png, false));
        CHECK(m.UndoCount() == undoBefore + 1);
        const MediaCell& cell = *panel.Model().CellAt(0);
        CHECK(cell.locked);
        CHECK(cell.sourceText == "Local");
        CHECK(std::filesystem::equivalent(cell.file, png));
        CHECK(panel.Model().SizeText(0) == "30 x 20");
        CHECK(m.f.ui.editor->Stack().UndoText().find("Use Local Image") != std::string::npos);

        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK_FALSE(panel.Model().CellAt(0)->locked);
        CHECK(panel.Model().CellAt(0)->sourceText.starts_with("LaunchBox"));

        // The same through the file dialog (answered as the platform would), and made preferred.
        GDEFileDialog::SetNativeDialogsEnabled(false);
        panel.UseLocalImage(0, true);
        REQUIRE(panel.FileDialog() != nullptr);
        REQUIRE(panel.FileDialog()->IsWaiting());
        CHECK(panel.FileDialog()->Filters().size() == 2);
        GDEFileDialog::DeliverForTest(panel.FileDialog()->Generation(), {png}, false);
        m.f.ui.editor->Application().ProcessPending();
        GDEFileDialog::SetNativeDialogsEnabled(true);
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(panel.Model().CellAt(0)->sourceText == "Local");
        bool pinned = false;
        const MediaCacheStore cache = m.Cache();
        for (const auto& [id, record] : cache.Records())
            if (record.Source() == MediaSource::Local && record.IsPreferredFor(static_cast<std::int32_t>(GameImageMediaType::BoxFront)))
                pinned = true;
        CHECK(pinned);

        // A cancelled dialog changes nothing.
        GDEFileDialog::SetNativeDialogsEnabled(false);
        panel.UseLocalImage(1, false);
        GDEFileDialog::DeliverForTest(panel.FileDialog()->Generation(), {}, true);
        m.f.ui.editor->Application().ProcessPending();
        GDEFileDialog::SetNativeDialogsEnabled(true);
        CHECK(m.UndoCount() == undoBefore + 1);
    }

    TEST_CASE("A file that cannot be used is reported in a message dialog and the Output, and changes nothing")
    {
        UiMediaFixture m("UiMediaLocalError");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        TestLogCapture log;
        const std::size_t undoBefore = m.UndoCount();
        CHECK_FALSE(panel.UseLocalImageFile(0, m.f.ui.folder.Path() / "Local" / "missing.png", false));
        CHECK(m.UndoCount() == undoBefore);
        CHECK(log.Count(LogLevel::Error, "Use Local Image") == 1);
        REQUIRE(panel.MessageDialog() != nullptr);
        CHECK_FALSE(panel.LastError().empty());
        const std::filesystem::path text = m.f.ui.folder.Path() / "Local" / "notes.txt";
        std::filesystem::create_directories(text.parent_path());
        std::ofstream(text) << "not an image";
        CHECK_FALSE(panel.UseLocalImageFile(1, text, false));
        CHECK(m.UndoCount() == undoBefore);
        CHECK(log.Count(LogLevel::Error, "Use Local Image") == 2);
    }

    TEST_CASE("A file dropped on a cell is that slot's local image in one undo step; empty space and a drop with no cell do nothing")
    {
        UiMediaFixture m("UiMediaDrop");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        m.ShowPanel();
        REQUIRE(panel.Grid()->IsVisibleEffective());
        const std::filesystem::path png = m.MakePng("dropped.png", 40, 30);
        const std::filesystem::path text = m.f.ui.folder.Path() / "Local" / "readme.txt";
        std::ofstream(text) << "text";
        GDEWindow& window = m.f.ui.editor->MainWindow();
        const std::size_t undoBefore = m.UndoCount();

        // Empty space: the header of the panel.
        const GDERect header = panel.HeaderLabel()->Geometry();
        m.f.ui.editor->Application().InjectFileDrop(window, {png.generic_string()}, panel.HeaderLabel()->MapToWindow({header.width * 0.5f, header.height * 0.5f}));
        m.f.ui.editor->Application().ProcessPending();
        CHECK(m.UndoCount() == undoBefore);

        // On the second cell, with a text file first: the first image file is used.
        m.f.ui.editor->Application().InjectFileDrop(window, {text.generic_string(), png.generic_string()}, m.CellCenter(1));
        m.f.ui.editor->Application().ProcessPending();
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(panel.Model().CellAt(1)->sourceText == "Local");
        CHECK(panel.Model().CellAt(1)->locked);
        CHECK(panel.Model().CellAt(0)->sourceText.starts_with("LaunchBox")); // the other cell is untouched
        CHECK(panel.Model().SizeText(1) == "40 x 30");
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(panel.Model().CellAt(1)->sourceText.starts_with("LaunchBox"));

        // Only a text file: the error says what is wrong.
        TestLogCapture log;
        m.f.ui.editor->Application().InjectFileDrop(window, {text.generic_string()}, m.CellCenter(0));
        m.f.ui.editor->Application().ProcessPending();
        CHECK(m.UndoCount() == undoBefore + 1); // the undone step is still on the redo side
        CHECK(log.Count(LogLevel::Error, "Use Local Image") == 1);
    }

    TEST_CASE("Painting writes the label and the state of each cell and asks the thumbnail cache for the pictures")
    {
        UiMediaFixture m("UiMediaPaint");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        m.f.ui.editor->MainWindow().SetLogicalSize({1280.0f, 3000.0f}); // tall enough for the whole cell
        m.ShowPanel();
        const auto recording = [&] {
            GDEDrawList list;
            m.f.ui.editor->MainWindow().BuildDrawList(list);
            return GDEDrawListRecorder::Record(list);
        };
        std::string text = recording();
        CHECK(text.find("Box") != std::string::npos);
        CHECK(text.find("Missing") != std::string::npos);
        CHECK(text.find("No Image") != std::string::npos);
        CHECK(text.find("Priority: High") != std::string::npos);
        CHECK(panel.Thumbnails().PendingCount() + panel.Thumbnails().ReadyCount() == 0);

        m.ScrapeMystic();
        text = recording();
        CHECK(text.find("LaunchBox") != std::string::npos);
        CHECK(text.find("Missing") == std::string::npos);
        // The pictures are requested while painting and arrive from the workers.
        REQUIRE(m.f.PumpUntil([&] { return panel.Thumbnails().ReadyCount() == 2; }));
        text = recording();
        CHECK(text.find("Loading...") == std::string::npos);
    }

    TEST_CASE("Lock and Unlock are one undo step each")
    {
        UiMediaFixture m("UiMediaLock");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        const std::size_t undoBefore = m.UndoCount();
        CHECK(panel.SetLocked(0, true));
        CHECK(m.UndoCount() == undoBefore + 1);
        CHECK(panel.Model().CellAt(0)->locked);
        CHECK(panel.Model().Look(0).locked);
        CHECK_FALSE(panel.SetLocked(0, true)); // already locked
        CHECK(panel.SetLocked(0, false));
        CHECK(m.UndoCount() == undoBefore + 2);
        CHECK_FALSE(panel.Model().CellAt(0)->locked);
        m.f.ui.editor->Stack().Undo();
        m.f.ui.Settle();
        CHECK(panel.Model().CellAt(0)->locked);
    }

    TEST_CASE("Scrape Game of the panel scrapes the shown game, also when a scraped node is what is selected")
    {
        UiMediaFixture m("UiMediaScrapeGame");
        RetroMediaPanel& panel = m.Panel();
        m.f.ui.Select(UiMediaFixture::MysticPath);
        CHECK(panel.CanScrapeGame());
        m.f.Scrape().ScrapeGame();
        REQUIRE(m.f.WaitForRuns(1));
        // A cell is selected: the editor's selection is a node, not the game.
        panel.Grid()->SetCurrentItem(0);
        m.f.ui.Settle();
        REQUIRE(dynamic_cast<ScraperGameMedia*>(m.f.ui.editor->Selection().Objects().front()) != nullptr);
        CHECK_FALSE(m.f.Scrape().CanScrapeGame()); // the stage 6 command works on selected games
        REQUIRE(panel.CanScrapeGame());
        m.f.data.AddSlot("Marquee", GameImageMediaType::Marquee, ImageSource::LaunchBoxOnly);
        panel.ScrapeGame();
        REQUIRE(m.f.WaitForRuns(2));
        for (const ScrapeSlotResult& slot : m.f.Scrape().LastScrape().slots)
            CHECK(slot.gameName == "Mystic Quest");
    }

    TEST_CASE("The alternatives marks are asked for the cells that are painted, once")
    {
        UiMediaFixture m("UiMediaMarks");
        RetroMediaPanel& panel = m.Panel();
        m.ScrapeMystic();
        CHECK(panel.Model().AlternativesAsked() == 0); // refreshing asks nothing
        (void)panel.Model().Look(0);
        CHECK(panel.Model().AlternativesAsked() == 1);
        (void)panel.Model().Look(0);
        CHECK(panel.Model().AlternativesAsked() == 1);
        (void)panel.Model().Look(1);
        CHECK(panel.Model().AlternativesAsked() == 2);
    }
}
