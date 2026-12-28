// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Imaging/MixLayout.h"

using namespace RetroManager;

namespace
{

MixLayoutValues Values()
{
    return MixLayoutValues{};
}

} // namespace

TEST_CASE("Natural size is the content size times Scale")
{
    MixLayoutValues v = Values();
    v.scaleX = 2.0;
    v.scaleY = 0.5;
    const MixPlacement p = MixLayout::Place(v, 100, 40, false, 1000, 500);
    CHECK(p.width == doctest::Approx(200.0));
    CHECK(p.height == doctest::Approx(20.0));
    CHECK(p.left == doctest::Approx(0.0));
    CHECK(p.top == doctest::Approx(0.0));
}

TEST_CASE("FitWithin fits the content inside FitSize keeping its aspect ratio")
{
    MixLayoutValues v = Values();
    v.sizeMode = SizeFitMode::FitWithin;
    v.fitWidth = 200;
    v.fitHeight = 100;
    SUBCASE("a wide picture is limited by the width")
    {
        const MixPlacement p = MixLayout::Place(v, 400, 100, false, 1000, 500);
        CHECK(p.width == doctest::Approx(200.0));
        CHECK(p.height == doctest::Approx(50.0));
    }
    SUBCASE("a tall picture is limited by the height")
    {
        const MixPlacement p = MixLayout::Place(v, 50, 200, false, 1000, 500);
        CHECK(p.width == doctest::Approx(25.0));
        CHECK(p.height == doctest::Approx(100.0));
    }
    SUBCASE("a small picture is enlarged to fit")
    {
        const MixPlacement p = MixLayout::Place(v, 20, 10, false, 1000, 500);
        CHECK(p.width == doctest::Approx(200.0));
        CHECK(p.height == doctest::Approx(100.0));
    }
    SUBCASE("without content, or with a size of 0, the box is FitSize itself")
    {
        const MixPlacement none = MixLayout::Place(v, 0, 0, false, 1000, 500);
        CHECK(none.width == doctest::Approx(200.0));
        CHECK(none.height == doctest::Approx(100.0));
        v.fitHeight = 0;
        const MixPlacement zero = MixLayout::Place(v, 400, 100, false, 1000, 500);
        CHECK(zero.width == doctest::Approx(200.0));
        CHECK(zero.height == doctest::Approx(0.0));
    }
}

TEST_CASE("Stretch is FitSize")
{
    MixLayoutValues v = Values();
    v.sizeMode = SizeFitMode::Stretch;
    v.fitWidth = 300;
    v.fitHeight = 20;
    const MixPlacement p = MixLayout::Place(v, 10, 10, false, 1000, 500);
    CHECK(p.width == doctest::Approx(300.0));
    CHECK(p.height == doctest::Approx(20.0));
}

TEST_CASE("A solid colour has no natural size: FitSize, or on Natural FitSize where set and the parent box where not")
{
    MixLayoutValues v = Values();
    v.sizeMode = SizeFitMode::Natural;
    v.scaleX = 5.0; // not used for a colour
    const MixPlacement parent = MixLayout::Place(v, 0, 0, true, 1920, 360);
    CHECK(parent.width == doctest::Approx(1920.0));
    CHECK(parent.height == doctest::Approx(360.0));
    v.fitWidth = 100;
    const MixPlacement mixed = MixLayout::Place(v, 0, 0, true, 1920, 360);
    CHECK(mixed.width == doctest::Approx(100.0));
    CHECK(mixed.height == doctest::Approx(360.0));
    v.fitHeight = 50;
    v.sizeMode = SizeFitMode::FitWithin;
    const MixPlacement fit = MixLayout::Place(v, 400, 400, true, 1920, 360);
    CHECK(fit.width == doctest::Approx(100.0));
    CHECK(fit.height == doctest::Approx(50.0));
    v.sizeMode = SizeFitMode::Stretch;
    v.fitWidth = 0;
    CHECK(MixLayout::Place(v, 0, 0, true, 1920, 360).width == doctest::Approx(0.0));
}

TEST_CASE("The top-left is Anchor x parent box + Pos - Origin x own box, and the pivot is Origin x own box")
{
    MixLayoutValues v = Values();
    v.sizeMode = SizeFitMode::Stretch;
    v.fitWidth = 100;
    v.fitHeight = 40;
    v.anchorX = 0.5;
    v.anchorY = 1.0;
    v.posX = 10;
    v.posY = -5;
    v.originX = 0.5;
    v.originY = 1.0;
    v.rotation = 30;
    const MixPlacement p = MixLayout::Place(v, 0, 0, false, 1000, 200);
    CHECK(p.left == doctest::Approx(500.0 + 10 - 50));
    CHECK(p.top == doctest::Approx(200.0 - 5 - 40));
    CHECK(p.pivotX == doctest::Approx(50.0));
    CHECK(p.pivotY == doctest::Approx(40.0));
    CHECK(p.rotation == doctest::Approx(30.0));
}

TEST_CASE("Opacity is clamped to 0..1 and z index and visibility are carried")
{
    MixLayoutValues v = Values();
    v.opacity = 1.5;
    v.zIndex = 3;
    v.visible = false;
    MixPlacement p = MixLayout::Place(v, 10, 10, false, 100, 100);
    CHECK(p.opacity == 1.0);
    CHECK(p.zIndex == 3.0);
    CHECK_FALSE(p.visible);
    v.opacity = -2;
    CHECK(MixLayout::Place(v, 10, 10, false, 100, 100).opacity == 0.0);
}

TEST_CASE("The inverse of a drag: the Pos for a new top-left puts the box there")
{
    MixLayoutValues v = Values();
    v.sizeMode = SizeFitMode::Stretch;
    v.fitWidth = 100;
    v.fitHeight = 40;
    v.anchorX = 0.5;
    v.anchorY = 0.5;
    v.originX = 0.25;
    v.originY = 0.75;
    v.rotation = 45;
    v.posX = 7;
    v.posY = 9;
    const MixPlacement before = MixLayout::Place(v, 0, 0, false, 800, 600);
    double posX = 0;
    double posY = 0;
    MixLayout::PosForTopLeft(v, before.width, before.height, 800, 600, before.left + 33.5, before.top - 12.0, posX, posY);
    CHECK(posX == doctest::Approx(7 + 33.5));
    CHECK(posY == doctest::Approx(9 - 12.0));
    v.posX = posX;
    v.posY = posY;
    const MixPlacement after = MixLayout::Place(v, 0, 0, false, 800, 600);
    CHECK(after.left == doctest::Approx(before.left + 33.5));
    CHECK(after.top == doctest::Approx(before.top - 12.0));
    // The pivot moved with the box by the same amount.
    CHECK(after.left + after.pivotX == doctest::Approx(before.left + before.pivotX + 33.5));
}

TEST_CASE("The inverse of a resize: Scale for Natural with content, else FitSize")
{
    MixLayoutValues v = Values();
    SUBCASE("Natural with content writes Scale")
    {
        const MixSizeEdit edit = MixLayout::SizeForBox(v, 200, 100, false, 300, 50);
        CHECK(edit.setsScale);
        CHECK(edit.scaleX == doctest::Approx(1.5));
        CHECK(edit.scaleY == doctest::Approx(0.5));
        v.scaleX = edit.scaleX;
        v.scaleY = edit.scaleY;
        const MixPlacement p = MixLayout::Place(v, 200, 100, false, 1000, 1000);
        CHECK(p.width == doctest::Approx(300.0));
        CHECK(p.height == doctest::Approx(50.0));
    }
    SUBCASE("FitWithin and Stretch write FitSize")
    {
        v.sizeMode = SizeFitMode::Stretch;
        const MixSizeEdit edit = MixLayout::SizeForBox(v, 200, 100, false, 300, 50);
        CHECK_FALSE(edit.setsScale);
        CHECK(edit.fitWidth == doctest::Approx(300.0));
        CHECK(edit.fitHeight == doctest::Approx(50.0));
        v.fitWidth = edit.fitWidth;
        v.fitHeight = edit.fitHeight;
        CHECK(MixLayout::Place(v, 200, 100, false, 1000, 1000).width == doctest::Approx(300.0));
        v.sizeMode = SizeFitMode::FitWithin;
        const MixSizeEdit fit = MixLayout::SizeForBox(v, 200, 100, false, 120, 60);
        CHECK_FALSE(fit.setsScale);
        CHECK(fit.fitWidth == doctest::Approx(120.0));
    }
    SUBCASE("a colour, or Natural without content, writes FitSize")
    {
        const MixSizeEdit colour = MixLayout::SizeForBox(v, 0, 0, true, 80, 40);
        CHECK_FALSE(colour.setsScale);
        CHECK(colour.fitWidth == doctest::Approx(80.0));
        const MixSizeEdit none = MixLayout::SizeForBox(v, 0, 0, false, 80, 40);
        CHECK_FALSE(none.setsScale);
    }
}
