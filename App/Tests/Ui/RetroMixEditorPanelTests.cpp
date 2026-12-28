// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cmath>

#include "Docking/GDEDockLayout.h"
#include "GDSetPropertyCommand.h"
#include "Support/TestPixels.h"
#include "UiMixFixture.h"
#include "Views/RetroGamePickerDialog.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

Color PixelOf(RetroMixEditorPanel& panel, int x, int y)
{
    REQUIRE(panel.LastResult().image != nullptr);
    return TestPixels::At(*panel.LastResult().image, x, y);
}

const GDECanvasItem* ItemOf(RetroMixEditorPanel& panel, const UniqueId& layer)
{
    return panel.Canvas()->FindItem(layer.Bits());
}

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// Shows the Mix tab for the mix, with the canvas at zoom 2 centred, and returns when the composite is there.
void Prepare(UiMixFixture& f, const UniqueId& what)
{
    f.ShowPanel();
    f.Show(what);
    f.Panel().Canvas()->SetZoom(2.0);
    f.Panel().Canvas()->Centre();
    f.ui.Settle();
}

float PosX(UiMixFixture& f, const UniqueId& layer)
{
    return f.Find<MixLayer>(layer)->Transform()->Pos().x;
}
float PosY(UiMixFixture& f, const UniqueId& layer)
{
    return f.Find<MixLayer>(layer)->Transform()->Pos().y;
}

} // namespace

TEST_SUITE("RetroMixEditorPanel")
{
    TEST_CASE("The Mix tab is a fixed tab beside Media and asks for a mix until one is selected")
    {
        UiMixFixture f("UiMixTab");
        REQUIRE(f.ui.editor->Layout().FindPanel(RetroMixEditorPanel::PanelId) != nullptr);
        RetroMixEditorPanel& panel = f.Panel();
        f.ui.editor->Selection().Clear();
        f.ui.Settle();
        CHECK(panel.MixId().IsNull());
        CHECK(panel.PlaceholderLabel()->IsVisible());
        CHECK(panel.PlaceholderLabel()->Text() == "Select a mix under Mixes to edit it");
        CHECK_FALSE(panel.Canvas()->IsVisible());
        // A game alone does not make a mix.
        f.Select(f.mystic);
        CHECK(panel.MixId().IsNull());
        CHECK(panel.PlaceholderLabel()->IsVisible());
    }

    TEST_CASE("Selecting a mix, a fallback, a layer or a mix configuration shows the level it belongs to")
    {
        UiMixFixture f("UiMixTargets");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        CHECK(panel.MixId() == f.marquee);
        CHECK(panel.LevelId() == f.marquee);
        CHECK_FALSE(panel.PlaceholderLabel()->IsVisible());
        CHECK(panel.HeaderLabel()->Text() == "Mix: Marquee Mix");
        REQUIRE(panel.LevelPicker()->ItemCount() == 2);
        CHECK(panel.LevelPicker()->ItemText(0) == "Marquee Mix");
        CHECK(panel.LevelPicker()->ItemText(1) == "Plain (fallback)");
        CHECK(panel.LevelPicker()->CurrentIndex() == 0);
        CHECK(panel.Canvas()->CanvasWidth() == 200);
        CHECK(panel.Canvas()->CanvasHeight() == 100);

        f.Show(f.plain);
        CHECK(panel.LevelId() == f.plain);
        CHECK(panel.LevelPicker()->CurrentIndex() == 1);
        CHECK(panel.HeaderLabel()->Text() == "Mix: Marquee Mix > Plain");
        CHECK(PixelOf(panel, 10, 10).g == 200);

        // A layer of the first level shows that level, with the layer selected.
        f.Show(f.logo);
        CHECK(panel.LevelId() == f.marquee);
        CHECK(panel.LayerId() == f.logo);
        CHECK(panel.Canvas()->SelectedItem() == f.logo.Bits());

        // A mix configuration shows its mix.
        f.Show(f.plain);
        f.Show(f.config);
        CHECK(panel.LevelId() == f.marquee);
        CHECK(panel.LayerId().IsNull());

        // Anything else keeps the mix, and the header names it.
        f.Select(f.mystic);
        CHECK(panel.MixId() == f.marquee);
        CHECK(panel.HeaderLabel()->Text() == "Mix: Marquee Mix");
        f.ui.editor->Selection().Clear();
        f.ui.Settle();
        CHECK(panel.MixId() == f.marquee);
    }

    TEST_CASE("The composite arrives with the canvas size and the pixels of the layers, and the outlines are the placed layers")
    {
        UiMixFixture f("UiMixComposite");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        // The first scraped game with a complete level is Mystic Quest.
        CHECK(panel.GameId() == f.mystic);
        REQUIRE(panel.LastResult().image != nullptr);
        CHECK(panel.LastResult().image->width == 200);
        CHECK(panel.LastResult().image->height == 100);
        CHECK(panel.Canvas()->Image() == panel.LastResult().image);
        const Color back = PixelOf(panel, 5, 5);
        CHECK(back.r == 20);
        CHECK(back.b == 60);
        const Color logo = PixelOf(panel, 100, 50);
        CHECK(logo.b == 255);
        CHECK(logo.r == 0);
        // The logo is 40 x 20 fitted into 100 x 50 (box 100 x 50), centred on the canvas.
        CHECK(PixelOf(panel, 55, 30).b == 255);
        CHECK(PixelOf(panel, 45, 30).b == 60);

        REQUIRE(panel.Items().items.size() == 2);
        const GDECanvasItem* logoItem = ItemOf(panel, f.logo);
        REQUIRE(logoItem != nullptr);
        CHECK(logoItem->x == doctest::Approx(50.0));
        CHECK(logoItem->y == doctest::Approx(25.0));
        CHECK(logoItem->width == doctest::Approx(100.0));
        CHECK(logoItem->height == doctest::Approx(50.0));
        CHECK(logoItem->movable);
        const GDECanvasItem* backItem = ItemOf(panel, f.back);
        REQUIRE(backItem != nullptr);
        CHECK(backItem->width == doctest::Approx(200.0));
        CHECK(Contains(panel.StatusLabel()->Text(), "For Mystic Quest: Marquee Mix applies"));
    }

    TEST_CASE("Changing the preview game recomposes; a game that has only the fallback says so and the mix level shows what exists")
    {
        UiMixFixture f("UiMixPreview");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        const std::uint64_t composed = panel.ComposedCount();
        REQUIRE(panel.SetPreviewGame(f.zeta));
        REQUIRE(f.WaitIdle());
        CHECK(panel.ComposedCount() > composed);
        CHECK(panel.GameButton()->Text() == "Zeta Quest");
        CHECK(Contains(panel.StatusLabel()->Text(), "For Zeta Quest: the fallback Plain applies"));
        CHECK(Contains(panel.StatusLabel()->Text(), "lacks for this game"));
        CHECK(Contains(panel.StatusLabel()->Text(), "Logo"));
        // The mix level is shown with the layers that exist: no logo.
        CHECK(PixelOf(panel, 100, 50).b == 60);
        // The logo still has an outline at its placed box (FitSize, as it has no picture).
        const GDECanvasItem* logoItem = ItemOf(panel, f.logo);
        REQUIRE(logoItem != nullptr);
        CHECK(logoItem->width == doctest::Approx(100.0));

        f.Show(f.plain);
        CHECK(PixelOf(panel, 100, 50).g == 200);
        CHECK(panel.AppliedLevel() == 1);

        // Previous and Next step through the games of the system.
        CHECK(panel.PreviousButton()->IsEnabled());
        CHECK_FALSE(panel.NextButton()->IsEnabled());
        REQUIRE(panel.StepGame(false));
        CHECK(panel.GameId() == f.mystic);
        CHECK_FALSE(panel.StepGame(false));
        REQUIRE(f.WaitIdle());
        CHECK(panel.AppliedLevel() == 0);
    }

    TEST_CASE("A game selected in the tree becomes the preview game while Follow selection is on")
    {
        UiMixFixture f("UiMixFollow");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        CHECK(panel.GameId() == f.mystic);
        f.Select(f.zeta);
        REQUIRE(f.WaitIdle());
        CHECK(panel.GameId() == f.zeta);
        CHECK(panel.MixId() == f.marquee);
        CHECK(Contains(panel.StatusLabel()->Text(), "For Zeta Quest"));

        panel.SetFollowSelection(false);
        f.Select(f.mystic);
        REQUIRE(f.WaitIdle());
        CHECK(panel.GameId() == f.zeta);
        panel.SetFollowSelection(true);
        f.ui.Settle();
        REQUIRE(f.WaitIdle());
        CHECK(panel.GameId() == f.mystic);
    }

    TEST_CASE("The game picker is a dialog with a filter and the system picker lists the systems that have scraped games")
    {
        UiMixFixture f("UiMixPicker");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        REQUIRE(panel.SystemPicker()->ItemCount() == 1);
        CHECK(Contains(panel.SystemPicker()->ItemText(0), "snes"));
        CHECK(Contains(panel.SystemPicker()->ItemText(0), "2 games"));
        REQUIRE(panel.ChooseGame());
        RetroGamePickerDialog* dialog = panel.PickerDialog();
        REQUIRE(dialog != nullptr);
        CHECK(dialog->Model().RowCount() == 2);
        dialog->SetSearchText("zeta");
        CHECK(dialog->Model().RowCount() == 1);
        CHECK(dialog->SelectedGame() == f.zeta);
        dialog->Close(GDEDialogResult::Ok);
        f.ui.Settle();
        CHECK(panel.PickerDialog() == nullptr);
        CHECK(panel.GameId() == f.zeta);
        REQUIRE(f.WaitIdle());
        CHECK(panel.GameButton()->Text() == "Zeta Quest");
    }

    TEST_CASE("Clicking an outline selects the layer in the tree and selecting a layer in the tree selects its outline")
    {
        UiMixFixture f("UiMixSelectionSync");
        Prepare(f, f.marquee);
        RetroMixEditorPanel& panel = f.Panel();
        f.MouseDown(f.WindowPoint(100, 50));
        f.MouseUp(f.WindowPoint(100, 50));
        f.ui.Settle();
        REQUIRE(f.ui.editor->Selection().Objects().size() == 1);
        CHECK(f.ui.editor->Selection().Objects().front()->Id() == f.logo);
        CHECK(panel.LayerId() == f.logo);
        CHECK(f.UndoCount() == 0);

        f.Select(f.back);
        CHECK(panel.Canvas()->SelectedItem() == f.back.Bits());
        CHECK(panel.LayerId() == f.back);
        // The level stays the same: no recomposition for a change of selection inside it.
        CHECK_FALSE(panel.IsBusy());

        // A click on empty space inside no outline but the back layer selects that one; a click outside the canvas deselects and selects the mix.
        f.MouseDown(f.WindowPoint(-20, -20));
        f.MouseUp(f.WindowPoint(-20, -20));
        f.ui.Settle();
        CHECK(panel.LayerId().IsNull());
        REQUIRE(f.ui.editor->Selection().Objects().size() == 1);
        CHECK(f.ui.editor->Selection().Objects().front()->Id() == f.marquee);
    }

    TEST_CASE("A move drag writes Pos once, at the end, in one undo step; undo restores it and the picture is made again")
    {
        UiMixFixture f("UiMixMove");
        Prepare(f, f.marquee);
        RetroMixEditorPanel& panel = f.Panel();
        const std::uint64_t composed = panel.ComposedCount();
        const std::size_t undo = f.UndoCount();
        f.MouseDown(f.WindowPoint(100, 50));
        f.MouseMove(f.WindowPoint(105, 54));
        f.MouseMove(f.WindowPoint(110, 58));
        // During the drag only the outline moves: nothing was written.
        CHECK(f.UndoCount() == undo);
        CHECK(PosX(f, f.logo) == doctest::Approx(0.0f));
        REQUIRE(panel.Canvas()->IsDragging());
        f.MouseUp(f.WindowPoint(110, 58));
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Move Layer") != std::string::npos);
        CHECK(PosX(f, f.logo) == doctest::Approx(10.0f));
        CHECK(PosY(f, f.logo) == doctest::Approx(8.0f));
        REQUIRE(f.WaitIdle());
        CHECK(panel.ComposedCount() > composed);
        CHECK(ItemOf(panel, f.logo)->x == doctest::Approx(60.0));
        CHECK(PixelOf(panel, 155, 40).b == 255);

        f.ui.editor->Stack().Undo();
        REQUIRE(f.WaitIdle());
        CHECK(PosX(f, f.logo) == doctest::Approx(0.0f));
        CHECK(ItemOf(panel, f.logo)->x == doctest::Approx(50.0));
        CHECK(PixelOf(panel, 155, 40).b == 60);
    }

    TEST_CASE("Escape cancels a drag: nothing is written and the outline goes back")
    {
        UiMixFixture f("UiMixCancel");
        Prepare(f, f.marquee);
        RetroMixEditorPanel& panel = f.Panel();
        const std::size_t undo = f.UndoCount();
        f.MouseDown(f.WindowPoint(100, 50));
        f.MouseMove(f.WindowPoint(130, 70));
        REQUIRE(panel.Canvas()->IsDragging());
        f.Key(GDEKey::Escape);
        CHECK_FALSE(panel.Canvas()->IsDragging());
        f.MouseUp(f.WindowPoint(130, 70));
        CHECK(f.UndoCount() == undo);
        CHECK(PosX(f, f.logo) == doctest::Approx(0.0f));
        CHECK(ItemOf(panel, f.logo)->x == doctest::Approx(50.0));
    }

    TEST_CASE("Resizing a FitWithin layer writes FitSize and keeps the aspect of the picture")
    {
        UiMixFixture f("UiMixResize");
        Prepare(f, f.logo);
        RetroMixEditorPanel& panel = f.Panel();
        REQUIRE(panel.Canvas()->SelectedItem() == f.logo.Bits());
        const std::size_t undo = f.UndoCount();
        const auto handle = panel.Canvas()->HandlePosition(GDECanvasHandle::BottomRight);
        REQUIRE(handle.has_value());
        const GDEPoint from = panel.Canvas()->MapToWindow(*handle);
        f.MouseDown(from);
        // 20 x 10 canvas pixels at zoom 2.
        f.MouseMove({from.x + 40.0f, from.y + 20.0f});
        f.MouseUp({from.x + 40.0f, from.y + 20.0f});
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Resize Layer") != std::string::npos);
        const MixTransform* transform = f.Find<MixLayer>(f.logo)->Transform();
        CHECK(transform->FitSize().x == doctest::Approx(120.0f));
        CHECK(transform->FitSize().y == doctest::Approx(60.0f));
        CHECK(transform->Pos().x == doctest::Approx(10.0f));
        CHECK(transform->Pos().y == doctest::Approx(5.0f));
        REQUIRE(f.WaitIdle());
        const GDECanvasItem* item = ItemOf(panel, f.logo);
        REQUIRE(item != nullptr);
        CHECK(item->x == doctest::Approx(50.0));
        CHECK(item->width == doctest::Approx(120.0));
        CHECK(item->height == doctest::Approx(60.0));

        // A drag that makes the box wider than its aspect allows: FitSize takes it, the box that results is as tall as before.
        f.ui.editor->Stack().Undo();
        REQUIRE(f.WaitIdle());
        const GDEPoint start = panel.Canvas()->MapToWindow(*panel.Canvas()->HandlePosition(GDECanvasHandle::Right));
        f.MouseDown(start);
        f.MouseMove({start.x + 60.0f, start.y});
        f.MouseUp({start.x + 60.0f, start.y});
        CHECK(f.Find<MixLayer>(f.logo)->Transform()->FitSize().x == doctest::Approx(130.0f));
        REQUIRE(f.WaitIdle());
        CHECK(ItemOf(panel, f.logo)->width == doctest::Approx(100.0));
        CHECK(ItemOf(panel, f.logo)->height == doctest::Approx(50.0));
    }

    TEST_CASE("Rotating writes Rotation in one undo step")
    {
        UiMixFixture f("UiMixRotate");
        Prepare(f, f.logo);
        RetroMixEditorPanel& panel = f.Panel();
        const std::size_t undo = f.UndoCount();
        const auto handle = panel.Canvas()->HandlePosition(GDECanvasHandle::Rotate);
        REQUIRE(handle.has_value());
        const GDEPoint from = panel.Canvas()->MapToWindow(*handle);
        // The pivot is the centre of the canvas; a point straight to its right is a quarter turn clockwise.
        const GDEPoint target = f.WindowPoint(180, 50);
        f.MouseDown(from);
        f.MouseMove(f.WindowPoint(150, 20));
        f.MouseMove(target);
        f.MouseUp(target);
        CHECK(f.UndoCount() == undo + 1);
        CHECK(f.ui.editor->Stack().UndoText().find("Rotate Layer") != std::string::npos);
        CHECK(f.Find<MixLayer>(f.logo)->Transform()->Rotation() == doctest::Approx(90.0f).epsilon(0.01));
        CHECK(PosX(f, f.logo) == doctest::Approx(0.0f));
        REQUIRE(f.WaitIdle());
        CHECK(ItemOf(panel, f.logo)->rotation == doctest::Approx(90.0).epsilon(0.01));
    }

    TEST_CASE("The arrow keys nudge by 1 (Shift: 10) canvas pixels, one undo step for each key press")
    {
        UiMixFixture f("UiMixNudge");
        Prepare(f, f.marquee);
        RetroMixEditorPanel& panel = f.Panel();
        f.MouseDown(f.WindowPoint(100, 50));
        f.MouseUp(f.WindowPoint(100, 50));
        REQUIRE(panel.LayerId() == f.logo);
        const std::size_t undo = f.UndoCount();
        f.Key(GDEKey::Right);
        CHECK(f.UndoCount() == undo + 1);
        CHECK(PosX(f, f.logo) == doctest::Approx(1.0f));
        f.Key(GDEKey::Down, GDEModifiers::Shift);
        CHECK(f.UndoCount() == undo + 2);
        CHECK(PosY(f, f.logo) == doctest::Approx(10.0f));
        // Back and forth before the picture is made again: the model follows each key.
        f.Key(GDEKey::Left);
        CHECK(PosX(f, f.logo) == doctest::Approx(0.0f));
        CHECK(f.UndoCount() == undo + 3);
        REQUIRE(f.WaitIdle());
        CHECK(ItemOf(panel, f.logo)->x == doctest::Approx(50.0));
        CHECK(ItemOf(panel, f.logo)->y == doctest::Approx(35.0));
    }

    TEST_CASE("A property edit, an undo and a change of what a source resolves to recompose the picture")
    {
        UiMixFixture f("UiMixRecompose");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        CHECK(PixelOf(panel, 5, 5).b == 60);
        MixLayer* back = f.Find<MixLayer>(f.back);
        auto command = GDSetPropertyCommand::Create(*back, "FillColor", Value::From(Color{200, 10, 10, 255}));
        REQUIRE(command.has_value());
        f.ui.editor->Stack().Execute(std::move(*command));
        REQUIRE(f.WaitIdle());
        CHECK(PixelOf(panel, 5, 5).r == 200);
        f.ui.editor->Stack().Undo();
        REQUIRE(f.WaitIdle());
        CHECK(PixelOf(panel, 5, 5).r == 20);
        f.ui.editor->Stack().Redo();
        REQUIRE(f.WaitIdle());
        CHECK(PixelOf(panel, 5, 5).r == 200);

        // A burst of changes in one pass of the loop gives one recomposition.
        const std::uint64_t composed = panel.ComposedCount();
        for (int i = 0; i < 5; ++i)
        {
            auto step = GDSetPropertyCommand::Create(*back, "FillColor", Value::From(Color{static_cast<std::uint8_t>(100 + i), 0, 0, 255}));
            REQUIRE(step.has_value());
            f.ui.editor->Stack().Execute(std::move(*step));
        }
        REQUIRE(f.WaitIdle());
        CHECK(panel.ComposedCount() == composed + 1);
        CHECK(PixelOf(panel, 5, 5).r == 104);
    }

    TEST_CASE("Closing the project while a picture is being made is clean")
    {
        UiMixFixture f("UiMixClose");
        RetroMixEditorPanel& panel = f.Panel();
        f.Select(f.marquee);
        // The recomposition is only asked for: close the project before it runs, then again with the worker already started.
        f.ui.editor->Documents().RequestClose();
        f.ui.Settle();
        CHECK(panel.MixId().IsNull());
        CHECK(panel.PlaceholderLabel()->IsVisible());
        CHECK(panel.PlaceholderLabel()->Text() == "No project is open.");
        f.ui.document = nullptr;
        f.ui.Settle();
        REQUIRE(f.ui.editor->Documents().Open(f.mix.ProjectFolder() / "Test.rmproj"));
        f.ui.document = f.ui.editor->Documents().Current();
        f.Select(f.marquee);
        f.ui.editor->Application().ProcessPending(); // the worker starts
        f.ui.editor->Documents().RequestClose();
        f.ui.document = nullptr;
        f.ui.Settle();
        CHECK(panel.MixId().IsNull());
        for (int i = 0; i < 50; ++i)
            f.ui.editor->Application().ProcessPending();
    }

    TEST_CASE("A canvas size below 1 is said in the status line, not composed")
    {
        UiMixFixture f("UiMixNoCanvas");
        RetroMixEditorPanel& panel = f.Panel();
        f.Show(f.marquee);
        auto command = GDSetPropertyCommand::Create(*f.Find(f.marquee), "CanvasPixelSize", Value::From(Vector2{0.0f, 50.0f}));
        REQUIRE(command.has_value());
        f.ui.editor->Stack().Execute(std::move(*command));
        REQUIRE(f.WaitIdle());
        CHECK(Contains(panel.StatusLabel()->Text(), "canvas size"));
        CHECK(Contains(panel.StatusLabel()->Text(), "at least 1 x 1"));
        CHECK(panel.Canvas()->CanvasWidth() == 0);
    }
}

TEST_SUITE("RetroMixEditorPanel layers")
{
    TEST_CASE("Hidden layers have an outline that cannot be dragged, nested layers follow the rule of their parent, a Natural layer is resized by Scale")
    {
        UiMixFixture f("UiMixLayers", false);
        GDDocument& source = f.mix.Document();
        auto* mixImage = dynamic_cast<MixImage*>(source.Find(f.marquee));
        auto* logoLayer = dynamic_cast<MixLayer*>(source.Find(f.logo));
        MixLayer* sourceNested = f.mix.AddLayer(*logoLayer, "Nested");
        TestValues::SetEnum(*sourceNested, "Kind", "SolidColor");
        TestValues::SetEnum(*sourceNested->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*sourceNested->Transform(), "FitSize", 20.0f, 10.0f);
        TestValues::SetVector2(*sourceNested->Transform(), "Pos", 5.0f, 5.0f);
        MixLayer* hidden = f.mix.AddLayer(*mixImage, "Hidden");
        TestValues::SetEnum(*hidden, "Kind", "SolidColor");
        TestValues::SetEnum(*hidden->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*hidden->Transform(), "FitSize", 30.0f, 30.0f);
        TestValues::SetBool(*hidden->Display(), "Visible", false);
        MixLayer* natural = f.mix.AddLayer(*mixImage, "Natural", dynamic_cast<GDItem*>(source.Find(f.logoSource)));
        TestValues::SetVector2(*natural->Transform(), "Pos", 10.0f, 70.0f);
        const UniqueId nestedId = sourceNested->Id();
        const UniqueId hiddenId = hidden->Id();
        const UniqueId naturalId = natural->Id();
        f.Open();
        Prepare(f, f.marquee);
        RetroMixEditorPanel& panel = f.Panel();

        // The hidden layer: an outline, selectable, not movable.
        const GDECanvasItem* hiddenItem = ItemOf(panel, hiddenId);
        REQUIRE(hiddenItem != nullptr);
        CHECK(hiddenItem->selectable);
        CHECK_FALSE(hiddenItem->movable);
        f.Show(hiddenId);
        CHECK(panel.Canvas()->SelectedItem() == hiddenId.Bits());
        CHECK(Contains(panel.StatusLabel()->Text(), "Hidden is hidden"));

        // The nested layer of the unrotated Logo is draggable; with the Logo rotated it is not, and the status line says why.
        const GDECanvasItem* nestedItem = ItemOf(panel, nestedId);
        REQUIRE(nestedItem != nullptr);
        CHECK(nestedItem->movable);
        CHECK(nestedItem->x == doctest::Approx(55.0));
        f.Show(nestedId);
        CHECK(panel.LayerId() == nestedId);
        const std::size_t undo = f.UndoCount();
        f.MouseDown(f.WindowPoint(60, 30));
        f.MouseMove(f.WindowPoint(70, 36));
        f.MouseUp(f.WindowPoint(70, 36));
        CHECK(f.UndoCount() == undo + 1);
        CHECK(PosX(f, nestedId) == doctest::Approx(15.0f));
        CHECK(PosY(f, nestedId) == doctest::Approx(11.0f));
        REQUIRE(f.WaitIdle());

        auto rotate = GDSetPropertyCommand::Create(*f.Find<MixLayer>(f.logo)->Transform(), "Rotation", Value::From(30.0f));
        REQUIRE(rotate.has_value());
        f.ui.editor->Stack().Execute(std::move(*rotate));
        REQUIRE(f.WaitIdle());
        const GDECanvasItem* fixed = ItemOf(panel, nestedId);
        REQUIRE(fixed != nullptr);
        CHECK_FALSE(fixed->movable);
        CHECK(Contains(panel.StatusLabel()->Text(), "ancestor is rotated"));

        // A Natural layer: its Scale follows the dragged corner.
        f.Show(naturalId);
        const GDECanvasItem* naturalItem = ItemOf(panel, naturalId);
        REQUIRE(naturalItem != nullptr);
        CHECK(naturalItem->width == doctest::Approx(40.0));
        const GDEPoint corner = panel.Canvas()->MapToWindow(*panel.Canvas()->HandlePosition(GDECanvasHandle::BottomRight));
        f.MouseDown(corner);
        f.MouseMove({corner.x + 80.0f, corner.y + 40.0f});
        f.MouseUp({corner.x + 80.0f, corner.y + 40.0f});
        const MixTransform* transform = f.Find<MixLayer>(naturalId)->Transform();
        CHECK(transform->Scale().x == doctest::Approx(2.0f));
        CHECK(transform->Scale().y == doctest::Approx(2.0f));
        CHECK(transform->Pos().x == doctest::Approx(10.0f));
    }
}
