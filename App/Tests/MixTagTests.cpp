// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>

#include "Imaging/MixPlanBuilder.h"
#include "Imaging/MixTag.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;

namespace
{

// A plan for the mutation loop: a level with a media layer (with an operation and a nested layer) and a solid layer, plus an unused fallback level.
MixPlan MakePlan()
{
    MixPlan plan;
    MixLevelPlan level;
    level.name = "Level";
    level.canvasWidth = 64;
    level.canvasHeight = 16;
    level.complete = true;
    MixLayerPlan media;
    media.name = "Logo";
    media.source.kind = MixSourcePlan::Kind::GameMedia;
    media.source.file = "D:/Example/cache/snes/Game/Logo.png";
    media.source.exists = true;
    media.source.fileSize = 1234;
    media.source.fileTime = 5678;
    MixOperation op;
    op.kind = MixOperation::Kind::Resize;
    op.targetWidth = 10;
    media.operations.push_back(op);
    MixLayerPlan nested;
    nested.name = "Shine";
    nested.layout.posX = 2;
    media.children.push_back(nested);
    level.layers.push_back(media);
    MixLayerPlan solid;
    solid.name = "Back";
    solid.kind = MixLayerKind::SolidColor;
    solid.fill = Color{1, 2, 3, 255};
    level.layers.push_back(solid);
    MixLayerPlan hidden;
    hidden.name = "Hidden";
    hidden.layout.visible = false;
    level.layers.push_back(hidden);
    plan.levels.push_back(level);
    MixLevelPlan other = level;
    other.name = "Other";
    plan.levels.push_back(other);
    plan.activeLevel = 0;
    return plan;
}

constexpr int MutationCount = 30;

// Changes one thing that changes the picture; false when `which` is past the end.
void Mutate(MixPlan& plan, int which)
{
    MixLevelPlan& level = plan.levels[0];
    MixLayerPlan& logo = level.layers[0];
    MixLayerPlan& back = level.layers[1];
    switch (which)
    {
    case 0: level.canvasWidth = 65; break;
    case 1: level.canvasHeight = 17; break;
    case 2: logo.layout.posX = 1; break;
    case 3: logo.layout.posY = 1; break;
    case 4: logo.layout.anchorX = 0.5; break;
    case 5: logo.layout.anchorY = 0.5; break;
    case 6: logo.layout.originX = 0.5; break;
    case 7: logo.layout.originY = 0.5; break;
    case 8: logo.layout.rotation = 3; break;
    case 9: logo.layout.scaleX = 2; break;
    case 10: logo.layout.scaleY = 2; break;
    case 11: logo.layout.sizeMode = SizeFitMode::Stretch; break;
    case 12: logo.layout.fitWidth = 9; break;
    case 13: logo.layout.fitHeight = 9; break;
    case 14: logo.layout.opacity = 0.5; break;
    case 15: logo.layout.zIndex = 4; break;
    case 16: logo.layout.visible = false; break;
    case 17: logo.filter = TextureFilterMode::Nearest; break;
    case 18: logo.operations[0].targetWidth = 11; break;
    case 19: logo.operations[0].method = ResizeMethod::Horizontal; break;
    case 20: logo.operations.clear(); break;
    case 21: logo.children[0].layout.posX = 3; break;
    case 22: logo.children.clear(); break;
    case 23: back.fill = Color{1, 2, 4, 255}; break;
    case 24: back.kind = MixLayerKind::Media; break;
    case 25: std::swap(level.layers[0], level.layers[1]); break;
    case 26: logo.source.file = "D:/Example/cache/snes/Game/Other.png"; break;
    case 27: logo.source.fileSize = 1235; break;
    case 28: logo.source.fileTime = 5679; break;
    case 29: plan.activeLevel = 1; break;
    default: break;
    }
}

} // namespace

TEST_CASE("A tag is a deterministic SHA-1 of the active level")
{
    const MixPlan plan = MakePlan();
    const std::string tag = MixTag::Compute(plan);
    CHECK(tag.size() == 40);
    CHECK(MixTag::Compute(plan) == tag);
    CHECK(MixTag::Compute(MakePlan()) == tag);
    CHECK(MixTag::Describe(plan).starts_with("MixTag/" + std::to_string(MixTag::FormatVersion) + "\nlevel=0\ncanvas=64x16\n"));
    MixPlan none = plan;
    none.activeLevel = -1;
    CHECK(MixTag::Compute(none).empty());
}

TEST_CASE("Every value that changes the picture changes the tag")
{
    const std::string base = MixTag::Compute(MakePlan());
    for (int which = 0; which < MutationCount; ++which)
    {
        MixPlan plan = MakePlan();
        Mutate(plan, which);
        CHECK_MESSAGE(MixTag::Compute(plan) != base, "mutation " << which << " does not change the tag");
    }
}

TEST_CASE("What does not change the picture does not change the tag")
{
    const std::string base = MixTag::Compute(MakePlan());
    SUBCASE("names, ids and the game")
    {
        MixPlan plan = MakePlan();
        plan.levels[0].layers[0].name = "Renamed";
        plan.mixName = "Other name";
        plan.gameName = "Another game";
        plan.levels[0].layers[0].source.label = "Another label";
        CHECK(MixTag::Compute(plan) == base);
    }
    SUBCASE("a layer of a level that is not the active one")
    {
        MixPlan plan = MakePlan();
        plan.levels[1].layers[0].layout.posX = 99;
        plan.levels[1].canvasWidth = 1;
        CHECK(MixTag::Compute(plan) == base);
    }
    SUBCASE("anything of a hidden layer except that it is hidden")
    {
        MixPlan plan = MakePlan();
        plan.levels[0].layers[2].layout.posX = 50;
        plan.levels[0].layers[2].layout.opacity = 0.1;
        plan.levels[0].layers[2].filter = TextureFilterMode::Nearest;
        CHECK(MixTag::Compute(plan) == base);
    }
    SUBCASE("the fill colour of a layer that shows media")
    {
        MixPlan plan = MakePlan();
        plan.levels[0].layers[0].fill = Color{9, 9, 9, 255};
        CHECK(MixTag::Compute(plan) == base);
    }
}

TEST_CASE("The tag of a built plan follows the source files, and an unrelated game does not matter")
{
    TestMixFixture fixture("MixTagModel");
    RetroGame* game = fixture.AddGame("Mystic Quest");
    RetroGame* other = fixture.AddGame("Zeta Quest");
    auto* source = fixture.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
    MixImage* mix = fixture.AddMix("Marquee Mix", 64, 16);
    MixLayer* logo = fixture.AddLayer(*mix, "Logo", source);
    fixture.AddMixConfig("Marquee", "marquee", mix);
    const auto file = fixture.GiveGameImage(*game, *source, GameImageMediaType::ClearLogo, 8, 4, Color{255, 0, 0, 255});
    fixture.GiveGameImage(*other, *source, GameImageMediaType::ClearLogo, 8, 4, Color{0, 255, 0, 255});
    MixPlanBuilder builder(fixture.Document());

    const std::string first = MixTag::Compute(builder.Build(*mix, game));
    REQUIRE(first.size() == 40);
    CHECK(MixTag::Compute(builder.Build(*mix, game)) == first);

    // Another game's picture has nothing to do with this game's tag.
    fixture.GiveGameImage(*other, *source, GameImageMediaType::ClearLogo, 10, 10, Color{0, 0, 255, 255});
    CHECK(MixTag::Compute(builder.Build(*mix, game)) == first);

    // Touching the source file (a new size) changes it.
    TestMixFixture::WritePng(file, 9, 9, Color{255, 0, 0, 255});
    const std::string second = MixTag::Compute(builder.Build(*mix, game));
    CHECK(second != first);

    // A property of the layer changes it, and putting it back puts the tag back.
    TestValues::SetVector2(*logo->Transform(), "Pos", 5.0f, 0.0f);
    const std::string moved = MixTag::Compute(builder.Build(*mix, game));
    CHECK(moved != second);
    TestValues::SetVector2(*logo->Transform(), "Pos", 0.0f, 0.0f);
    CHECK(MixTag::Compute(builder.Build(*mix, game)) == second);
}
