// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>

#include "Application/GDEThumbnailCache.h"
#include "Commands/GDECommandRegistry.h"
#include "GDSetPropertyCommand.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Support/TestPixels.h"
#include "UiMixFixture.h"
#include "Views/RetroServiceCommands.h"
#include "Views/Jobs/RetroRunnerJob.h"
#include "Views/RetroMixThumbnailLoader.h"
#include "Widgets/GDEGridView.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

// The item of the mix cell of the Marquee configuration.
int MixItem(UiMixFixture& f)
{
    return f.Media().Model().ItemOfNode(f.config);
}

// The PNG files under the project folder that are not the scrape cache's (the made-up sources): a composed picture is never one of them.
std::size_t PicturesBesideProject(UiMixFixture& f)
{
    std::size_t count = 0;
    for (const auto& entry : fs::recursive_directory_iterator(f.mix.ProjectFolder()))
        if (entry.is_regular_file() && entry.path().extension() == ".png" && entry.path().generic_string().find("/cache/") == std::string::npos)
            ++count;
    return count;
}

bool Enabled(UiMixFixture& f, std::string_view id)
{
    const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
    REQUIRE_MESSAGE(command != nullptr, "no command " << id);
    return command->IsEnabled();
}

} // namespace

TEST_SUITE("RetroMixCells")
{
    TEST_CASE("A mix cell is there for the game's system, after the slots, with its label, state and tooltip")
    {
        UiMixFixture f("UiMixCell");
        f.Select(f.mystic);
        RetroMediaPanel& media = f.Media();
        const int item = MixItem(f);
        REQUIRE(item >= 0);
        // The mix input ("Logo Source") is still there as before, and the mix cell comes after it.
        CHECK(media.Model().ItemCount() == 2);
        CHECK(item == 1);
        const MediaCell* cell = media.Model().CellAt(item);
        REQUIRE(cell != nullptr);
        CHECK(cell->kind == MediaCell::Kind::Mix);
        CHECK(media.Model().CellAt(0)->kind == MediaCell::Kind::GameSlot);
        CHECK(media.Model().CellAt(0)->isMix);
        const RetroMediaCellLook look = media.Model().Look(item);
        CHECK(look.line1 == "Marquee (mix: Marquee Mix)");
        CHECK(look.line2 == "Marquee Mix");
        CHECK_FALSE(look.line2Warning);
        CHECK(look.line3 == "Output: marquee");
        CHECK(look.file.starts_with("mix:"));
        CHECK(look.loader != nullptr);
        CHECK_FALSE(look.locked);
        CHECK_FALSE(look.alternatives);
        const std::string tip = media.Model().ToolTipOfItem(item);
        CHECK(tip.find("Marquee (mix: Marquee Mix): Marquee Mix.") == 0);
        CHECK(tip.find("Generated") == std::string::npos);
        CHECK(media.Model().SizeText(item).empty());
        CHECK_FALSE(media.CanViewAlternatives(item));
        CHECK_FALSE(media.CanUseLocalImage(item));
        CHECK_FALSE(media.CanLock(item));
        CHECK(media.CanEditMix(item));
    }

    TEST_CASE("The thumbnail of a mix cell is the composite of the game, made on a worker")
    {
        UiMixFixture f("UiMixThumb");
        f.Select(f.mystic);
        RetroMediaPanel& media = f.Media();
        const RetroMediaCellLook look = media.Model().Look(MixItem(f));
        REQUIRE(look.loader != nullptr);
        CHECK(media.Thumbnails().Request(look.file, look.loader) == nullptr);
        REQUIRE(f.PumpUntil([&] { return media.Thumbnails().StateOf(look.file) == GDEThumbnailState::Ready; }));
        const GDImageHandle image = media.Thumbnails().Get(look.file);
        REQUIRE(image != nullptr);
        CHECK(image->width == 200);
        CHECK(image->height == 100);
        // The logo is in the middle: blue.
        CHECK(TestPixels::At(*image, 100, 50).b == 255);
        // The same picture is asked for by its tag, so another request is served from the cache.
        CHECK(media.Thumbnails().Request(look.file, look.loader) != nullptr);
        // Composed in memory from the plan: no file of the picture exists anywhere (no Generated folder, no picture beside the project's cache).
        CHECK_FALSE(fs::exists(f.mix.ProjectFolder() / "Generated"));
        CHECK(PicturesBesideProject(f) == 0);
    }

    TEST_CASE("The key of a mix picture is its tag: the same layout is served from the cache, a changed layer composes again, and Undo finds the first picture")
    {
        UiMixFixture f("UiMixKey");
        f.Select(f.mystic);
        RetroMediaPanel& media = f.Media();
        const RetroMediaCellLook first = media.Model().Look(MixItem(f));
        REQUIRE(first.file.starts_with("mix:"));
        CHECK(first.file == RetroMixThumbnailLoader::KeyOf(media.Model().MixOf(*media.Model().CellAt(MixItem(f)))->tag));
        CHECK(media.Thumbnails().Request(first.file, first.loader) == nullptr);
        REQUIRE(f.PumpUntil([&] { return media.Thumbnails().StateOf(first.file) == GDEThumbnailState::Ready; }));
        // Selecting the game again rebuilds the cells: the tag is the same, so the picture is there at once (no recomposition).
        f.Select(f.zeta);
        f.Select(f.mystic);
        const RetroMediaCellLook again = media.Model().Look(MixItem(f));
        CHECK(again.file == first.file);
        CHECK(media.Thumbnails().Request(again.file, again.loader) != nullptr);
        // A layer property changes the picture and its key.
        auto command = GDSetPropertyCommand::Create(*f.Find<MixLayer>(f.logo)->Transform(), "Pos", Value::From(Vector2{4.0f, 2.0f}));
        REQUIRE(command.has_value());
        f.ui.editor->Stack().Execute(std::move(*command));
        f.ui.Settle();
        const RetroMediaCellLook changed = media.Model().Look(MixItem(f));
        CHECK(changed.file != first.file);
        CHECK(media.Thumbnails().Request(changed.file, changed.loader) == nullptr);
        REQUIRE(f.PumpUntil([&] { return media.Thumbnails().StateOf(changed.file) == GDEThumbnailState::Ready; }));
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(media.Model().Look(MixItem(f)).file == first.file);
        CHECK(PicturesBesideProject(f) == 0);
    }

    TEST_CASE("A game with no layout gets a cell that cannot be built: no thumbnail, the missing look, the reason in the tooltip")
    {
        UiMixFixture f("UiMixCannot", false);
        // A second mix that needs the logo and has no fallback: Zeta Quest has no logo, so nothing can be built for it.
        auto* source = dynamic_cast<GDItem*>(f.mix.Document().Find(f.logoSource));
        MixImage* only = f.mix.AddMix("Logo Only", 100, 50);
        f.mix.AddLayer(*only, "Logo", source);
        const UniqueId bannerId = f.mix.AddMixConfig("Banner", "banner", only)->Id();
        f.Open();
        f.Select(f.zeta);
        RetroMediaPanel& media = f.Media();
        const int item = media.Model().ItemOfNode(bannerId);
        REQUIRE(item >= 0);
        const RetroMediaCellLook look = media.Model().Look(item);
        CHECK(look.line2 == "Cannot be built: missing Logo");
        CHECK(look.line2Warning);
        CHECK(look.file.empty());
        CHECK(look.loader == nullptr);
        CHECK(look.placeholder == "Cannot be built");
        const std::string tip = media.Model().ToolTipOfItem(item);
        CHECK(tip.find("Logo") != std::string::npos);
        CHECK(media.CanEditMix(item));
        // The marquee cell of the same game uses its fallback and has a picture.
        const RetroMediaCellLook marquee = media.Model().Look(MixItem(f));
        CHECK(marquee.line2 == "fallback: Plain");
        CHECK(marquee.file.starts_with("mix:"));
        // Mystic Quest has the logo: its Banner cell can be built.
        f.Select(f.mystic);
        CHECK(media.Model().Look(media.Model().ItemOfNode(bannerId)).file.starts_with("mix:"));
    }

    TEST_CASE("Edit Mix (menu and double click) opens the Mix tab for the cell's mix with this game as the preview game")
    {
        UiMixFixture f("UiMixEdit");
        // The Mix tab does not follow the selection here: Edit Mix is what gives it the game.
        f.Panel().SetFollowSelection(false);
        f.Select(f.zeta);
        RetroMediaPanel& media = f.Media();
        const int item = MixItem(f);
        REQUIRE(item >= 0);
        CHECK(f.Panel().GameId() != f.zeta);
        REQUIRE(media.EditMix(item));
        REQUIRE(f.WaitIdle());
        CHECK(f.Panel().MixId() == f.marquee);
        CHECK(f.Panel().GameId() == f.zeta);
        CHECK(f.Panel().LevelId() == f.marquee);
        // Selecting the cell selected the configuration; the Media tab stays on the game.
        CHECK(media.TargetId() == f.zeta);

        f.Select(f.mystic);
        CHECK(f.Panel().GameId() == f.zeta);
        media.Grid()->ItemActivated.Emit(MixItem(f));
        REQUIRE(f.WaitIdle());
        CHECK(f.Panel().GameId() == f.mystic);
        CHECK(f.Panel().MixId() == f.marquee);
    }

    TEST_CASE("The context menu of a mix cell has Edit Mix, the two file entries disabled and none of the image entries")
    {
        UiMixFixture f("UiMixMenu");
        f.Select(f.mystic);
        GDEMenuModel model;
        f.Media().BuildMenuFor(MixItem(f), model);
        std::vector<std::string> labels;
        for (const GDEMenuItem& entry : model.Items())
            if (entry.kind == GDEMenuItem::Kind::Custom)
            {
                labels.push_back(entry.label);
                if (entry.tag == RetroMediaPanel::TagEditMix)
                    CHECK(entry.enabled);
                // A mix is composed in memory: it has no file to open, so the two entries are there and disabled.
                if (entry.tag == RetroMediaPanel::TagOpen || entry.tag == RetroMediaPanel::TagShowInFolder)
                    CHECK_FALSE(entry.enabled);
            }
        CHECK(labels == std::vector<std::string>{"&Edit Mix", "&Open in Default Program", "Show in &Folder", "&Scrape Game"});
        // A slot cell keeps its menu.
        GDEMenuModel slot;
        f.Media().BuildMenuFor(0, slot);
        bool hasAlternatives = false;
        for (const GDEMenuItem& entry : slot.Items())
            hasAlternatives = hasAlternatives || entry.tag == RetroMediaPanel::TagViewAlternatives;
        CHECK(hasAlternatives);
    }

    TEST_CASE("The mix commands are in the Mix submenu and the Mixes node's context menu")
    {
        UiMixFixture f("UiMixMenus");
        GDEMenuModel model;
        f.extensions->BuildMenu("Collection", model);
        const GDEMenuItem* submenu = nullptr;
        for (const GDEMenuItem& item : model.Items())
            if (item.kind == GDEMenuItem::Kind::Submenu && item.label == RetroMixCommands::MenuTitle)
                submenu = &item;
        REQUIRE(submenu != nullptr);
        std::vector<std::string> ids;
        for (const GDEMenuItem& item : submenu->children)
            if (item.kind == GDEMenuItem::Kind::Command)
                ids.push_back(item.commandId);
        CHECK(ids == std::vector<std::string>{"Retro.AddMarqueeMix"});
        for (const std::string& id : ids)
        {
            const GDECommand* command = f.ui.editor->Application().Commands().Find(id);
            REQUIRE(command != nullptr);
            CHECK(command->DefaultChord().empty());
            CHECK_FALSE(command->Description().empty());
            CHECK(command->IsEnabled());
        }
        f.ui.Select("Scraper/Mixes");
        GDEMenuModel context;
        f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", context);
        bool found = false;
        for (const GDEMenuItem& item : context.Items())
            found = found || item.commandId == RetroMixCommands::AddMarqueeMixId;
        CHECK(found);
    }

    TEST_CASE("Add Marquee Mix is disabled while a scrape holds the cache, and without a project")
    {
        UiMixFixture f("UiMixExclusive");
        CHECK(Enabled(f, RetroMixCommands::AddMarqueeMixId));
        REQUIRE(f.extensions->Scrape().BeginExternalRun());
        CHECK_FALSE(Enabled(f, RetroMixCommands::AddMarqueeMixId));
        f.extensions->Scrape().EndExternalRun();
        CHECK(Enabled(f, RetroMixCommands::AddMarqueeMixId));

        // Without a project nothing is enabled.
        f.ui.editor->Documents().RequestClose();
        f.ui.document = nullptr;
        f.ui.Settle();
        CHECK_FALSE(Enabled(f, RetroMixCommands::AddMarqueeMixId));
    }

    TEST_CASE("Add Marquee Mix from the command: one undo step, the new mix is shown, a second run adds no second tag")
    {
        UiMixFixture f("UiMixAddMarquee");
        const std::size_t undo = f.UndoCount();
        f.Commands().AddMarqueeMix();
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Add Marquee Mix") != std::string::npos);
        CHECK(f.Commands().LastStatus().find("added the mix \"Marquee Mix 2\"") != std::string::npos);
        // The fixture has a "Marquee" configuration with the tag "marquee" already: no second one, and the Output panel says so.
        CHECK(f.Commands().LastLogText().find("already published by Marquee") != std::string::npos);
        REQUIRE(f.WaitIdle());
        CHECK(f.Panel().MixId() != f.marquee);
        CHECK(f.Document().Root() != nullptr);
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK_FALSE(f.ui.editor->Stack().CanUndo());
    }
}
