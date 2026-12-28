// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Imaging/MixImageOps.h"
#include "Support/TestPixels.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;
using GenericData::GDImage;

namespace
{

std::shared_ptr<const GDImage> Apply(const std::shared_ptr<const GDImage>& image, const MixOperation& op, std::string* warning = nullptr)
{
    auto result = MixImageOps::Apply(image, op, warning);
    REQUIRE(result.has_value());
    return *result;
}

MixOperation Clip(ClipAnchor anchor, double w, double h)
{
    MixOperation op;
    op.kind = MixOperation::Kind::Clip;
    op.clipAnchor = anchor;
    op.clipWidth = w;
    op.clipHeight = h;
    return op;
}

MixOperation Resize(ResizeMethod method, int tw, int th, double sw, double sh)
{
    MixOperation op;
    op.kind = MixOperation::Kind::Resize;
    op.name = "Resize";
    op.method = method;
    op.targetWidth = tw;
    op.targetHeight = th;
    op.scaleWidth = sw;
    op.scaleHeight = sh;
    return op;
}

MixOperation Transform(double tx, double ty, double rotation)
{
    MixOperation op;
    op.kind = MixOperation::Kind::Transform;
    op.translateX = tx;
    op.translateY = ty;
    op.rotation = rotation;
    return op;
}

} // namespace

TEST_CASE("Clip takes a window at each of the nine anchors")
{
    std::shared_ptr<const GDImage> source = TestPixels::Gradient(10, 8);
    struct Case
    {
        ClipAnchor anchor;
        int x;
        int y;
    };
    const Case cases[] = {{ClipAnchor::TopLeft, 0, 0},     {ClipAnchor::TopCenter, 3, 0},     {ClipAnchor::TopRight, 6, 0},
                          {ClipAnchor::CenterLeft, 0, 2},  {ClipAnchor::Center, 3, 2},        {ClipAnchor::CenterRight, 6, 2},
                          {ClipAnchor::BottomLeft, 0, 4},  {ClipAnchor::BottomCenter, 3, 4},  {ClipAnchor::BottomRight, 6, 4}};
    for (const Case& c : cases)
    {
        const auto clipped = Apply(source, Clip(c.anchor, 4, 4));
        REQUIRE(clipped->width == 4);
        REQUIRE(clipped->height == 4);
        CHECK(TestPixels::Same(TestPixels::At(*clipped, 0, 0), TestPixels::At(*source, c.x, c.y)));
        CHECK(TestPixels::Same(TestPixels::At(*clipped, 3, 3), TestPixels::At(*source, c.x + 3, c.y + 3)));
    }
}

TEST_CASE("Clip: a size of 0 on an axis keeps the full extent and a larger size is clamped; a full clip is the input itself")
{
    std::shared_ptr<const GDImage> source = TestPixels::Gradient(10, 8);
    const auto column = Apply(source, Clip(ClipAnchor::Center, 4, 0));
    CHECK(column->width == 4);
    CHECK(column->height == 8);
    const auto big = Apply(source, Clip(ClipAnchor::TopLeft, 100, 100));
    CHECK(big == source);
    CHECK(Apply(source, Clip(ClipAnchor::Center, 0, 0)) == source);
}

TEST_CASE("Resize Uniform keeps the aspect ratio for a target, a scale or both")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(20, 10, Color{9, 9, 9, 255});
    SUBCASE("target width")
    {
        const auto out = Apply(source, Resize(ResizeMethod::Uniform, 40, 0, 0, 0));
        CHECK(out->width == 40);
        CHECK(out->height == 20);
    }
    SUBCASE("target height")
    {
        const auto out = Apply(source, Resize(ResizeMethod::Uniform, 0, 5, 0, 0));
        CHECK(out->width == 10);
        CHECK(out->height == 5);
    }
    SUBCASE("both targets fit inside the box")
    {
        const auto out = Apply(source, Resize(ResizeMethod::Uniform, 100, 30, 0, 0));
        CHECK(out->width == 60);
        CHECK(out->height == 30);
    }
    SUBCASE("a scale")
    {
        const auto out = Apply(source, Resize(ResizeMethod::Uniform, 0, 0, 0.5, 0));
        CHECK(out->width == 10);
        CHECK(out->height == 5);
    }
    SUBCASE("two different scales: ScaleWidth is used and a warning says so")
    {
        std::string warning;
        const auto out = Apply(source, Resize(ResizeMethod::Uniform, 0, 0, 2.0, 3.0), &warning);
        CHECK(out->width == 40);
        CHECK(out->height == 20);
        CHECK_FALSE(warning.empty());
    }
}

TEST_CASE("Resize Horizontal and Vertical change one axis")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(20, 10, Color{9, 9, 9, 255});
    const auto wide = Apply(source, Resize(ResizeMethod::Horizontal, 50, 0, 0, 0));
    CHECK(wide->width == 50);
    CHECK(wide->height == 10);
    const auto half = Apply(source, Resize(ResizeMethod::Horizontal, 0, 0, 0.5, 0));
    CHECK(half->width == 10);
    const auto tall = Apply(source, Resize(ResizeMethod::Vertical, 0, 30, 0, 0));
    CHECK(tall->width == 20);
    CHECK(tall->height == 30);
    const auto doubled = Apply(source, Resize(ResizeMethod::Vertical, 0, 0, 0, 2.0));
    CHECK(doubled->height == 20);
}

TEST_CASE("Resize does nothing, and says why, when a target and a scale conflict on one axis or the method has no field")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(20, 10, Color{9, 9, 9, 255});
    std::string warning;
    CHECK(Apply(source, Resize(ResizeMethod::Uniform, 40, 0, 2.0, 0), &warning) == source);
    CHECK_FALSE(warning.empty());
    warning.clear();
    CHECK(Apply(source, Resize(ResizeMethod::Uniform, 0, 40, 0, 2.0), &warning) == source);
    CHECK_FALSE(warning.empty());
    warning.clear();
    // Horizontal with only a height set: nothing to do.
    CHECK(Apply(source, Resize(ResizeMethod::Horizontal, 0, 40, 0, 0), &warning) == source);
    CHECK_FALSE(warning.empty());
    warning.clear();
    CHECK(Apply(source, Resize(ResizeMethod::Vertical, 40, 0, 0, 0), &warning) == source);
    CHECK_FALSE(warning.empty());
    // An inert operation (no field at all) is silent.
    warning.clear();
    CHECK(Apply(source, Resize(ResizeMethod::Uniform, 0, 0, 0, 0), &warning) == source);
    CHECK(warning.empty());
}

TEST_CASE("Resize with an absurd size is an Error, not a crash")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(20, 10, Color{9, 9, 9, 255});
    auto result = MixImageOps::Apply(source, Resize(ResizeMethod::Uniform, 2000000, 0, 0, 0));
    CHECK_FALSE(result.has_value());
}

TEST_CASE("Transform rotates about the centre into the rotated bounds")
{
    std::shared_ptr<const GDImage> source = TestPixels::TwoHalves(8, 4, Color{255, 0, 0, 255}, Color{0, 0, 255, 255});
    SUBCASE("90 degrees clockwise turns an 8 x 4 picture into 4 x 8 with the left half on top")
    {
        const auto out = Apply(source, Transform(0, 0, 90));
        REQUIRE(out->width == 4);
        REQUIRE(out->height == 8);
        CHECK(TestPixels::Same(TestPixels::At(*out, 1, 1), Color{255, 0, 0, 255}));
        CHECK(TestPixels::Same(TestPixels::At(*out, 2, 6), Color{0, 0, 255, 255}));
    }
    SUBCASE("30 degrees grows the canvas to the rotated bounds and leaves transparent corners")
    {
        const auto out = Apply(source, Transform(0, 0, 30));
        CHECK(out->width == 9); // 8 cos 30 + 4 sin 30 = 8.93
        CHECK(out->height == 8); // 8 sin 30 + 4 cos 30 = 7.46
        CHECK(TestPixels::At(*out, 0, 0).a == 0);
        CHECK(TestPixels::At(*out, out->width / 2, out->height / 2).a == 255);
    }
}

TEST_CASE("Transform translation enlarges by the absolute offset and shifts by the positive part")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(6, 4, Color{10, 20, 30, 255});
    SUBCASE("a positive offset leaves the transparent strip before the picture")
    {
        const auto out = Apply(source, Transform(3, 2, 0));
        REQUIRE(out->width == 9);
        REQUIRE(out->height == 6);
        CHECK(TestPixels::At(*out, 0, 0).a == 0);
        CHECK(TestPixels::At(*out, 2, 5).a == 0);
        CHECK(TestPixels::Same(TestPixels::At(*out, 3, 2), Color{10, 20, 30, 255}));
        CHECK(TestPixels::Same(TestPixels::At(*out, 8, 5), Color{10, 20, 30, 255}));
    }
    SUBCASE("a negative offset leaves the strip after the picture")
    {
        const auto out = Apply(source, Transform(-3, -2, 0));
        REQUIRE(out->width == 9);
        REQUIRE(out->height == 6);
        CHECK(TestPixels::Same(TestPixels::At(*out, 0, 0), Color{10, 20, 30, 255}));
        CHECK(TestPixels::At(*out, 8, 5).a == 0);
    }
}

TEST_CASE("Transform with no rotation and no translation is the input itself, and ApplyAll runs in order")
{
    std::shared_ptr<const GDImage> source = TestPixels::Solid(6, 4, Color{10, 20, 30, 255});
    CHECK(Apply(source, Transform(0, 0, 0)) == source);

    std::vector<MixOperation> ops{Clip(ClipAnchor::TopLeft, 4, 4), Resize(ResizeMethod::Uniform, 8, 0, 0, 0), Resize(ResizeMethod::Uniform, 8, 0, 2.0, 0)};
    std::vector<std::string> warnings;
    auto result = MixImageOps::ApplyAll(source, ops, &warnings);
    REQUIRE(result.has_value());
    CHECK((*result)->width == 8);
    CHECK((*result)->height == 8);
    REQUIRE(warnings.size() == 1);
    CHECK(warnings.front().starts_with("Resize: "));
}
