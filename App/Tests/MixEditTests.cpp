// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cmath>

#include "GDPngEncoder.h"
#include "GDTransaction.h"
#include "Imaging/MixCanvasItems.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixEdit.h"
#include "Imaging/MixEditTarget.h"
#include "Imaging/MixPlanBuilder.h"
#include "Imaging/MixPreviewGames.h"
#include "Support/TestFolder.h"
#include "Support/TestMixFixture.h"
#include "Support/TestPixels.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;
using GenericData::UniqueId;

namespace
{

constexpr double Tolerance = 1e-6;

// A top-level Stretch layer: box 100 x 50 at (10, 20).
MixLayerGeometry Stretched()
{
    MixLayerGeometry g;
    g.layerId = UniqueId(11);
    g.name = "Stretched";
    g.values.sizeMode = SizeFitMode::Stretch;
    g.values.fitWidth = 100.0;
    g.values.fitHeight = 50.0;
    g.values.posX = 10.0;
    g.values.posY = 20.0;
    g.boxWidth = 100.0;
    g.boxHeight = 50.0;
    g.parentWidth = 400.0;
    g.parentHeight = 200.0;
    return g;
}

MixDragBox BoxOf(const MixLayerGeometry& g, double x, double y)
{
    return {x, y, g.boxWidth, g.boxHeight, g.values.rotation};
}

} // namespace

TEST_SUITE("MixEdit")
{
    TEST_CASE("A move writes Pos from the dragged top-left, with the anchor and the origin taken into account")
    {
        MixLayerGeometry g = Stretched();
        MixEditResult edit = MixEdit::FromDrag(g, BoxOf(g, 10, 20), BoxOf(g, 15.5, 22.25));
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK(edit.UndoText() == "Move Layer");
        CHECK(edit.setsPos);
        CHECK_FALSE(edit.setsFitSize);
        CHECK_FALSE(edit.setsScale);
        CHECK_FALSE(edit.setsRotation);
        CHECK(std::abs(edit.posX - 15.5) < Tolerance);
        CHECK(std::abs(edit.posY - 22.25) < Tolerance);

        // Anchor at the centre of the parent, origin at the centre of the layer: topLeft = 0.5 * parent + pos - 0.5 * box.
        g.values.anchorX = 0.5;
        g.values.anchorY = 0.5;
        g.values.originX = 0.5;
        g.values.originY = 0.5;
        g.values.posX = 0.0;
        g.values.posY = 0.0;
        // topLeft is (200 - 50, 100 - 25) = (150, 75); drag it 10 right and 4 down.
        edit = MixEdit::FromDrag(g, BoxOf(g, 150, 75), BoxOf(g, 160, 79));
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK(std::abs(edit.posX - 10.0) < Tolerance);
        CHECK(std::abs(edit.posY - 4.0) < Tolerance);
    }

    TEST_CASE("A move of a rotated layer moves the box and writes Pos only; a drag to the same place and a layer that cannot be dragged change nothing")
    {
        MixLayerGeometry g = Stretched();
        g.values.rotation = 30.0;
        g.values.originX = 0.5;
        g.values.originY = 0.5;
        g.values.posX = 60.0; // box left = 60 - 50 = 10
        g.values.posY = 45.0; // top = 45 - 25 = 20
        MixDragBox before{10, 20, 100, 50, 30.0};
        MixDragBox after = before;
        after.x += 7.0;
        after.y -= 3.0;
        const MixEditResult edit = MixEdit::FromDrag(g, before, after);
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK_FALSE(edit.setsRotation);
        CHECK(std::abs(edit.posX - 67.0) < Tolerance);
        CHECK(std::abs(edit.posY - 42.0) < Tolerance);

        CHECK(MixEdit::FromDrag(g, before, before).kind == MixEditResult::Kind::None);
        g.editable = false;
        CHECK_FALSE(MixEdit::FromDrag(g, before, after).Changes());
        g.editable = true;
        g.hidden = true;
        CHECK_FALSE(MixEdit::FromDrag(g, before, after).Changes());
    }

    TEST_CASE("A nested layer under an unrotated parent is converted relative to the parent's box")
    {
        MixLayerGeometry g = Stretched();
        g.topLevel = false;
        g.parentCanvasX = 100.0;
        g.parentCanvasY = 50.0;
        g.parentWidth = 200.0;
        g.parentHeight = 80.0;
        g.values.posX = 5.0;
        g.values.posY = 6.0;
        const MixEditResult edit = MixEdit::FromDrag(g, BoxOf(g, 105, 56), BoxOf(g, 130, 60));
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK(std::abs(edit.posX - 30.0) < Tolerance);
        CHECK(std::abs(edit.posY - 10.0) < Tolerance);
    }

    TEST_CASE("Resizing writes FitSize for Stretch and FitWithin and Scale for Natural, and Pos when the top-left moves")
    {
        MixLayerGeometry g = Stretched();
        // Stretch, the bottom-right handle: 100 x 50 becomes 150 x 80.
        MixEditResult edit = MixEdit::FromDrag(g, BoxOf(g, 10, 20), {10, 20, 150, 80, 0});
        CHECK(edit.kind == MixEditResult::Kind::Resize);
        CHECK(edit.UndoText() == "Resize Layer");
        CHECK(edit.setsFitSize);
        CHECK_FALSE(edit.setsScale);
        CHECK(edit.fitWidth == doctest::Approx(150.0));
        CHECK(edit.fitHeight == doctest::Approx(80.0));
        CHECK_FALSE(edit.setsPos);

        // The top-left handle: the box grows to the left and up, so Pos moves as well.
        edit = MixEdit::FromDrag(g, BoxOf(g, 10, 20), {0, 5, 110, 65, 0});
        CHECK(edit.setsFitSize);
        CHECK(edit.setsPos);
        CHECK(edit.posX == doctest::Approx(0.0));
        CHECK(edit.posY == doctest::Approx(5.0));
        CHECK(edit.fitWidth == doctest::Approx(110.0));

        // Natural: the content is 80 x 40 at scale 1.25 (box 100 x 50); dragging to 200 x 100 makes the scale 2.5.
        MixLayerGeometry natural = Stretched();
        natural.values.sizeMode = SizeFitMode::Natural;
        natural.values.scaleX = 1.25;
        natural.values.scaleY = 1.25;
        edit = MixEdit::FromDrag(natural, BoxOf(natural, 10, 20), {10, 20, 200, 100, 0});
        CHECK(edit.kind == MixEditResult::Kind::Resize);
        CHECK(edit.setsScale);
        CHECK_FALSE(edit.setsFitSize);
        CHECK(edit.scaleX == doctest::Approx(2.5));
        CHECK(edit.scaleY == doctest::Approx(2.5));

        // A solid colour has no natural size: FitSize, even in Natural mode.
        MixLayerGeometry solid = natural;
        solid.solidColour = true;
        edit = MixEdit::FromDrag(solid, BoxOf(solid, 10, 20), {10, 20, 30, 20, 0});
        CHECK(edit.setsFitSize);
        CHECK_FALSE(edit.setsScale);
    }

    TEST_CASE("FitWithin keeps the aspect of the picture: the position is computed for the box that results")
    {
        // A square picture fitted into 200 x 100 gives a 100 x 100 box at the origin 0.5, 0.5 of a point at (150, 60): left 100, top 10.
        MixLayerGeometry g;
        g.layerId = UniqueId(5);
        g.values.sizeMode = SizeFitMode::FitWithin;
        g.values.fitWidth = 200.0;
        g.values.fitHeight = 100.0;
        g.values.originX = 0.5;
        g.values.originY = 0.5;
        g.values.posX = 150.0;
        g.values.posY = 60.0;
        g.boxWidth = 100.0;
        g.boxHeight = 100.0;
        g.parentWidth = 400.0;
        g.parentHeight = 200.0;
        // The person drags the right handle out to a box 160 wide and 100 high, left edge kept at 100.
        const MixEditResult edit = MixEdit::FromDrag(g, {100, 10, 100, 100, 0}, {100, 10, 160, 100, 0});
        REQUIRE(edit.kind == MixEditResult::Kind::Resize);
        CHECK(edit.setsFitSize);
        CHECK(edit.fitWidth == doctest::Approx(160.0));
        CHECK(edit.fitHeight == doctest::Approx(100.0));
        // The box that results is still 100 x 100 (the picture is square): the left edge stays at 100, so Pos = 100 + 50.
        CHECK_FALSE(edit.setsPos);
    }

    TEST_CASE("A rotation writes only Rotation, rounded to a tenth of a degree, and an equal direction is no change")
    {
        MixLayerGeometry g = Stretched();
        MixEditResult edit = MixEdit::FromDrag(g, BoxOf(g, 10, 20), {10, 20, 100, 50, 33.37});
        CHECK(edit.kind == MixEditResult::Kind::Rotate);
        CHECK(edit.UndoText() == "Rotate Layer");
        CHECK(edit.setsRotation);
        CHECK_FALSE(edit.setsPos);
        CHECK(edit.rotation == doctest::Approx(33.4));

        g.values.rotation = 270.0;
        MixDragBox start{10, 20, 100, 50, 270.0};
        CHECK(MixEdit::FromDrag(g, start, {10, 20, 100, 50, -90.0}).kind == MixEditResult::Kind::None);
        CHECK(MixEdit::FromDrag(g, start, {10, 20, 100, 50, -45.0}).kind == MixEditResult::Kind::Rotate);
    }

    TEST_CASE("Values are rounded and a value that is the same after rounding is not written")
    {
        MixLayerGeometry g = Stretched();
        MixEditResult edit = MixEdit::FromDrag(g, BoxOf(g, 10, 20), BoxOf(g, 12.3456, 20.004));
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK(edit.posX == doctest::Approx(12.35));
        CHECK(edit.posY == doctest::Approx(20.0));
        // A drag by a thousandth changes nothing.
        CHECK_FALSE(MixEdit::FromDrag(g, BoxOf(g, 10, 20), BoxOf(g, 10.001, 20.001)).Changes());
        CHECK(MixEdit::RoundPosition(1.005 + 3.0) == doctest::Approx(4.0).epsilon(0.01));
        CHECK(MixEdit::RoundRotation(12.34) == doctest::Approx(12.3));
        CHECK(MixEdit::RoundScale(1.23456) == doctest::Approx(1.235));
    }

    TEST_CASE("A nudge is a move of the given amount")
    {
        MixLayerGeometry g = Stretched();
        const MixEditResult edit = MixEdit::FromNudge(g, BoxOf(g, 10, 20), 10.0, -1.0);
        CHECK(edit.kind == MixEditResult::Kind::Move);
        CHECK(edit.posX == doctest::Approx(20.0));
        CHECK(edit.posY == doctest::Approx(19.0));
    }

    TEST_CASE("Apply writes the values of an edit in one undo step, and nothing for an edit that changes nothing")
    {
        TestMixFixture f("MixEditApply");
        MixImage* mix = f.AddMix("Mix", 200, 100);
        MixLayer* layer = f.AddLayer(*mix, "Layer");
        TestValues::SetVector2(*layer->Transform(), "FitSize", 100.0f, 50.0f);
        auto& stack = f.project.Stack();
        const std::size_t before = stack.Count();

        MixEditResult edit;
        edit.kind = MixEditResult::Kind::Resize;
        edit.setsPos = true;
        edit.posX = 12.5;
        edit.posY = 7.0;
        edit.setsFitSize = true;
        edit.fitWidth = 120.0;
        edit.fitHeight = 60.0;
        std::string problem;
        REQUIRE(MixEdit::Apply(stack, *layer, edit, problem));
        CHECK(problem.empty());
        CHECK(stack.Count() == before + 1);
        CHECK(stack.UndoText().find("Resize Layer") != std::string::npos);
        CHECK(layer->Transform()->Pos().x == doctest::Approx(12.5f));
        CHECK(layer->Transform()->Pos().y == doctest::Approx(7.0f));
        CHECK(layer->Transform()->FitSize().x == doctest::Approx(120.0f));

        MixEditResult rotate;
        rotate.kind = MixEditResult::Kind::Rotate;
        rotate.setsRotation = true;
        rotate.rotation = 45.5;
        REQUIRE(MixEdit::Apply(stack, *layer, rotate, problem));
        CHECK(layer->Transform()->Rotation() == doctest::Approx(45.5f));
        CHECK(stack.Count() == before + 2);

        stack.Undo();
        CHECK(layer->Transform()->Rotation() == doctest::Approx(0.0f));
        stack.Undo();
        CHECK(layer->Transform()->Pos().x == doctest::Approx(0.0f));
        CHECK(layer->Transform()->FitSize().x == doctest::Approx(100.0f));

        const std::size_t count = stack.Count();
        CHECK_FALSE(MixEdit::Apply(stack, *layer, MixEditResult(), problem));
        CHECK(stack.Count() == count);
    }
}

namespace
{

Color Red{255, 0, 0, 255};

// A hand-made one-level plan with solid-colour layers (no files), composed with the compositor.
struct Scene
{
    MixPlan plan;
    TestFolder folder{"MixItemsScene"};

    Scene()
    {
        MixLevelPlan level;
        level.id = UniqueId(1);
        level.name = "Level";
        level.canvasWidth = 400;
        level.canvasHeight = 200;
        level.complete = true;
        plan.levels.push_back(level);
        plan.activeLevel = 0;
    }

    static MixLayerPlan Solid(std::uint64_t id, const std::string& name, double x, double y, double w, double h)
    {
        MixLayerPlan layer;
        layer.id = UniqueId(id);
        layer.name = name;
        layer.kind = MixLayerKind::SolidColor;
        layer.fill = Red;
        layer.layout.posX = x;
        layer.layout.posY = y;
        layer.layout.sizeMode = SizeFitMode::Stretch;
        layer.layout.fitWidth = w;
        layer.layout.fitHeight = h;
        return layer;
    }

    MixCanvasItemSet Items()
    {
        MixComposeOptions options;
        options.skipMissing = true;
        const auto result = MixCompositor::ComposeLevel(plan, 0, options);
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : std::string(result.error().Message())));
        return MixCanvasItems::Build(plan.levels[0], *result);
    }
};

} // namespace

TEST_SUITE("MixCanvasItems")
{
    TEST_CASE("A top-level layer is an outline at its placed box; one that is rotated about its centre keeps the pivot fraction")
    {
        Scene scene;
        scene.plan.levels[0].layers.push_back(Scene::Solid(10, "Plain", 10, 20, 100, 50));
        MixLayerPlan turned = Scene::Solid(20, "Turned", 300, 100, 40, 20);
        turned.layout.originX = 0.5;
        turned.layout.originY = 0.5;
        turned.layout.rotation = 90.0;
        scene.plan.levels[0].layers.push_back(turned);
        const MixCanvasItemSet set = scene.Items();
        REQUIRE(set.items.size() == 2);
        const MixCanvasItem* plain = set.ItemOf(10);
        REQUIRE(plain != nullptr);
        CHECK(plain->x == doctest::Approx(10.0));
        CHECK(plain->y == doctest::Approx(20.0));
        CHECK(plain->width == doctest::Approx(100.0));
        CHECK(plain->height == doctest::Approx(50.0));
        CHECK(plain->rotation == doctest::Approx(0.0));
        CHECK(plain->movable);
        CHECK(plain->resizable);
        CHECK(plain->rotatable);
        const MixCanvasItem* item = set.ItemOf(20);
        REQUIRE(item != nullptr);
        // The unrotated box is centred on (300, 100).
        CHECK(item->x == doctest::Approx(280.0));
        CHECK(item->y == doctest::Approx(90.0));
        CHECK(item->width == doctest::Approx(40.0));
        CHECK(item->height == doctest::Approx(20.0));
        CHECK(item->rotation == doctest::Approx(90.0));
        CHECK(item->pivotX == doctest::Approx(0.5));
        CHECK(item->pivotY == doctest::Approx(0.5));
        const MixLayerGeometry* geometry = set.GeometryOf(20);
        REQUIRE(geometry != nullptr);
        CHECK(geometry->topLevel);
        CHECK(geometry->editable);
        CHECK(geometry->parentWidth == doctest::Approx(400.0));
    }

    TEST_CASE("A pivot that is not the centre is found from the corners of a rotated layer")
    {
        Scene scene;
        MixLayerPlan layer = Scene::Solid(30, "Corner", 200, 100, 60, 40);
        layer.layout.originX = 0.0;
        layer.layout.originY = 1.0;
        layer.layout.rotation = 30.0;
        scene.plan.levels[0].layers.push_back(layer);
        const MixCanvasItemSet set = scene.Items();
        REQUIRE(set.items.size() == 1);
        const MixCanvasItem& item = set.items[0];
        // The pivot is the bottom-left corner of the box, at (200, 100): left 200, top 100 - 40.
        CHECK(item.x == doctest::Approx(200.0));
        CHECK(item.y == doctest::Approx(60.0));
        CHECK(item.rotation == doctest::Approx(30.0));
        CHECK(item.pivotX == doctest::Approx(0.0));
        CHECK(item.pivotY == doctest::Approx(1.0));
    }

    TEST_CASE("A nested layer is placed against its parent: draggable below an unrotated parent, only selectable below a rotated one")
    {
        Scene scene;
        MixLayerPlan parent = Scene::Solid(40, "Parent", 100, 50, 200, 100);
        MixLayerPlan child = Scene::Solid(41, "Child", 10, 5, 30, 20);
        parent.children.push_back(child);
        scene.plan.levels[0].layers.push_back(parent);
        MixLayerPlan turnedParent = Scene::Solid(50, "TurnedParent", 100, 50, 200, 100);
        turnedParent.layout.rotation = 45.0;
        turnedParent.children.push_back(Scene::Solid(51, "TurnedChild", 10, 5, 30, 20));
        scene.plan.levels[0].layers.push_back(turnedParent);
        const MixCanvasItemSet set = scene.Items();

        const MixCanvasItem* nested = set.ItemOf(41);
        REQUIRE(nested != nullptr);
        CHECK(nested->x == doctest::Approx(110.0));
        CHECK(nested->y == doctest::Approx(55.0));
        CHECK(nested->movable);
        const MixLayerGeometry* geometry = set.GeometryOf(41);
        REQUIRE(geometry != nullptr);
        CHECK_FALSE(geometry->topLevel);
        CHECK(geometry->editable);
        CHECK(geometry->parentCanvasX == doctest::Approx(100.0));
        CHECK(geometry->parentCanvasY == doctest::Approx(50.0));
        CHECK(geometry->parentWidth == doctest::Approx(200.0));
        // The drag of the nested box becomes a Pos relative to the parent.
        const MixEditResult edit = MixEdit::FromDrag(*geometry, {110, 55, 30, 20, 0}, {140, 65, 30, 20, 0});
        CHECK(edit.posX == doctest::Approx(40.0));
        CHECK(edit.posY == doctest::Approx(15.0));

        const MixCanvasItem* fixed = set.ItemOf(51);
        REQUIRE(fixed != nullptr);
        CHECK(fixed->selectable);
        CHECK_FALSE(fixed->movable);
        CHECK_FALSE(fixed->resizable);
        CHECK_FALSE(fixed->rotatable);
        REQUIRE(set.fixed.size() == 1);
        CHECK(set.fixed[0].find("TurnedChild") != std::string::npos);
        CHECK(set.fixed[0].find("rotated") != std::string::npos);
        CHECK(fixed->rotation == doctest::Approx(45.0));
    }

    TEST_CASE("A hidden layer, and what is inside it, get a selectable outline that cannot be dragged, below the visible ones")
    {
        Scene scene;
        scene.plan.levels[0].layers.push_back(Scene::Solid(60, "Visible", 0, 0, 50, 50));
        MixLayerPlan hidden = Scene::Solid(61, "Hidden", 100, 100, 80, 40);
        hidden.layout.visible = false;
        hidden.children.push_back(Scene::Solid(62, "Inside", 5, 5, 10, 10));
        scene.plan.levels[0].layers.push_back(hidden);
        const MixCanvasItemSet set = scene.Items();
        REQUIRE(set.items.size() == 3);
        // Hidden ones first (underneath), the visible one last (on top).
        CHECK(set.items.back().id == 60);
        const MixCanvasItem* item = set.ItemOf(61);
        REQUIRE(item != nullptr);
        CHECK(item->x == doctest::Approx(100.0));
        CHECK(item->width == doctest::Approx(80.0));
        CHECK(item->selectable);
        CHECK_FALSE(item->movable);
        CHECK_FALSE(item->drawn);
        const MixLayerGeometry* geometry = set.GeometryOf(61);
        REQUIRE(geometry != nullptr);
        CHECK(geometry->hidden);
        const MixCanvasItem* inside = set.ItemOf(62);
        REQUIRE(inside != nullptr);
        CHECK(inside->x == doctest::Approx(105.0));
        CHECK_FALSE(inside->movable);
    }

    TEST_CASE("A layer without a box is listed instead of shown")
    {
        Scene scene;
        MixLayerPlan natural;
        natural.id = UniqueId(70);
        natural.name = "Missing Logo";
        natural.layout.sizeMode = SizeFitMode::Natural;
        natural.source.kind = MixSourcePlan::Kind::GameMedia;
        natural.source.exists = false;
        scene.plan.levels[0].layers.push_back(natural);
        scene.plan.levels[0].layers.push_back(Scene::Solid(71, "Fill", 0, 0, 20, 20));
        const MixCanvasItemSet set = scene.Items();
        CHECK(set.items.size() == 1);
        REQUIRE(set.empty.size() == 1);
        CHECK(set.empty[0] == "Missing Logo");
    }
}

TEST_SUITE("MixEditTarget")
{
    TEST_CASE("The level, mix and layer of a selected object")
    {
        TestMixFixture f("MixEditTarget");
        MixImage* mix = f.AddMix("Marquee Mix", 100, 50);
        MixImageFallback* fallback = f.AddFallback(*mix, "Fallback", 100, 50);
        MixLayer* top = f.AddLayer(*mix, "Top");
        MixLayer* nested = f.AddLayer(*top, "Nested");
        MixLayer* inFallback = f.AddLayer(*fallback, "In Fallback");
        MixGameMediaSource* embedded = f.AddEmbeddedGameSource(*nested, "Embedded", GameImageMediaType::ClearLogo);
        MixGameMediaSource* shared = f.AddSharedGameSource("Shared", GameImageMediaType::ClearLogo);
        ScraperGameMixConfig* config = f.AddMixConfig("Marquee", "marquee", mix);
        ScraperGameMixConfig* none = f.AddMixConfig("Empty", "empty", nullptr);
        GenericData::GDDocument& document = f.Document();

        MixEditTarget target = MixEditTarget::Of(document, *mix);
        CHECK(target.mixId == mix->Id());
        CHECK(target.levelId == mix->Id());
        CHECK(target.layerId.IsNull());

        target = MixEditTarget::Of(document, *fallback);
        CHECK(target.mixId == mix->Id());
        CHECK(target.levelId == fallback->Id());
        CHECK(target.layerId.IsNull());

        target = MixEditTarget::Of(document, *top);
        CHECK(target.levelId == mix->Id());
        CHECK(target.layerId == top->Id());

        // A nested layer, and a source embedded in it: the layer that holds it is selected.
        target = MixEditTarget::Of(document, *nested);
        CHECK(target.levelId == mix->Id());
        CHECK(target.layerId == nested->Id());
        target = MixEditTarget::Of(document, *embedded);
        CHECK(target.mixId == mix->Id());
        CHECK(target.layerId == nested->Id());

        target = MixEditTarget::Of(document, *inFallback);
        CHECK(target.mixId == mix->Id());
        CHECK(target.levelId == fallback->Id());
        CHECK(target.layerId == inFallback->Id());

        target = MixEditTarget::Of(document, *config);
        CHECK(target.mixId == mix->Id());
        CHECK(target.levelId == mix->Id());
        CHECK(target.configId == config->Id());

        CHECK_FALSE(MixEditTarget::Of(document, *shared).IsValid());
        CHECK_FALSE(MixEditTarget::Of(document, *none).IsValid());
        CHECK_FALSE(MixEditTarget::Of(document, *f.snes).IsValid());
    }
}

TEST_SUITE("MixPreviewGames")
{
    TEST_CASE("Systems and games are the scraped ones, in order; the first game is the first with a complete level, else the first game")
    {
        TestMixFixture f("MixPreviewGames");
        RetroGame* alpha = f.AddGame("Alpha Quest");
        RetroGame* beta = f.AddGame("Beta Quest");
        RetroGame* gamma = f.AddGame("Gamma Quest");
        f.AddGame("Nes Game", f.nes);
        f.project.AddSystem("gba"); // no scraped games
        auto* source = f.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        MixImage* mix = f.AddMix("Marquee Mix", 64, 16);
        f.AddLayer(*mix, "Logo", source);
        f.GiveGameImage(*beta, *source, GameImageMediaType::ClearLogo, 8, 8, Color{0, 0, 255, 255});
        GenericData::GDDocument& document = f.Document();

        const std::vector<MixPreviewSystem> systems = MixPreviewGames::Systems(document);
        REQUIRE(systems.size() == 2);
        CHECK(systems[0].systemId == f.snes->Id());
        CHECK(systems[0].tableId == "snes");
        CHECK(systems[0].games == 3);
        CHECK(systems[1].tableId == "nes");

        const std::vector<MixPreviewGame> games = MixPreviewGames::GamesOf(document, f.snes->Id());
        REQUIRE(games.size() == 3);
        CHECK(games[0].name == "Alpha Quest");
        CHECK(games[2].gameId == gamma->Id());
        CHECK(MixPreviewGames::SystemOf(document, beta->Id()) == f.snes->Id());
        CHECK(MixPreviewGames::GamesOf(document, UniqueId(99)).empty());

        MixPlanBuilder builder(document);
        // Only Beta has a logo, so only for Beta is the mix complete.
        CHECK(MixPreviewGames::InitialGame(document, builder, *mix) == beta->Id());
        MixImage* never = f.AddMix("Never Complete", 64, 16);
        auto* other = f.AddSharedGameSource("Other Source", GameImageMediaType::Marquee);
        f.AddLayer(*never, "Marquee", other);
        MixPlanBuilder second(document);
        CHECK(MixPreviewGames::InitialGame(document, second, *never) == alpha->Id());

        CHECK(MixPreviewGames::Neighbour(games, alpha->Id(), true) == beta->Id());
        CHECK(MixPreviewGames::Neighbour(games, alpha->Id(), false).IsNull());
        CHECK(MixPreviewGames::Neighbour(games, gamma->Id(), true).IsNull());
        CHECK(MixPreviewGames::Neighbour(games, gamma->Id(), false) == beta->Id());
        CHECK(MixPreviewGames::Neighbour(games, UniqueId(77), true) == alpha->Id());
        CHECK(MixPreviewGames::Neighbour(games, UniqueId(77), false) == gamma->Id());
        CHECK(MixPreviewGames::Neighbour({}, alpha->Id(), true).IsNull());
    }
}
