// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>

#include "GDPngEncoder.h"
#include "Imaging/MixCompositor.h"
#include "Support/TestFolder.h"
#include "Support/TestMixReference.h"
#include "Support/TestPixels.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;
using GenericData::GDImage;

namespace
{

constexpr Color Red{255, 0, 0, 255};
constexpr Color Green{0, 255, 0, 255};
constexpr Color Blue{0, 0, 255, 255};
constexpr Color Yellow{255, 255, 0, 255};
constexpr Color Clear{0, 0, 0, 0};

// A hand-made plan on a temp folder: one level, the layers added with Layer(). Every layer is a Media layer with a source file made from an image.
class Scene
{
public:
    explicit Scene(const std::string& name, int width = 32, int height = 16) : m_folder(name)
    {
        MixLevelPlan level;
        level.name = "Level";
        level.canvasWidth = width;
        level.canvasHeight = height;
        level.complete = true;
        m_plan.levels.push_back(level);
        m_plan.activeLevel = 0;
        m_plan.mixName = "Test Mix";
    }

    std::filesystem::path File(const std::string& name, const GDImage& image)
    {
        const std::filesystem::path file = m_folder.Path() / (name + ".png");
        REQUIRE(GenericData::GDPngEncoder::EncodeToFile(image, file).has_value());
        return file;
    }

    static MixSourcePlan Source(const std::filesystem::path& file)
    {
        MixSourcePlan source;
        source.kind = MixSourcePlan::Kind::GameMedia;
        source.label = file.stem().generic_string();
        source.file = file;
        source.exists = true;
        return source;
    }

    // A layer showing the image; Natural size, top-left at (x, y).
    MixLayerPlan Layer(const std::string& name, const GDImage& image, double x, double y)
    {
        MixLayerPlan layer;
        layer.name = name;
        layer.layout.posX = x;
        layer.layout.posY = y;
        layer.source = Source(File(name, image));
        return layer;
    }

    static MixLayerPlan Solid(const std::string& name, Color colour, double x, double y, double w, double h)
    {
        MixLayerPlan layer;
        layer.name = name;
        layer.kind = MixLayerKind::SolidColor;
        layer.fill = colour;
        layer.layout.posX = x;
        layer.layout.posY = y;
        layer.layout.sizeMode = SizeFitMode::Stretch;
        layer.layout.fitWidth = w;
        layer.layout.fitHeight = h;
        return layer;
    }

    void Add(MixLayerPlan layer) { m_plan.levels[0].layers.push_back(std::move(layer)); }
    MixPlan& Plan() { return m_plan; }

    GDImage Compose(const MixComposeOptions& options = {}) const
    {
        auto result = MixCompositor::Compose(m_plan, options);
        REQUIRE_MESSAGE(result.has_value(), (result ? "" : std::string(result.error().Message())));
        return *(*result).image;
    }

private:
    TestFolder m_folder;
    MixPlan m_plan;
};

void CheckPixel(const GDImage& image, int x, int y, Color expected, int tolerance = 0)
{
    const Color actual = TestPixels::At(image, x, y);
    CHECK_MESSAGE(TestPixels::Same(actual, expected, tolerance), "pixel (" << x << "," << y << ") is " << TestPixels::Text(actual) << ", expected "
                                                                         << TestPixels::Text(expected));
}

} // namespace

TEST_CASE("The canvas starts transparent and a single layer is copied pixel for pixel")
{
    Scene scene("MixSingle");
    auto picture = TestPixels::Gradient(8, 8);
    scene.Add(scene.Layer("Picture", *picture, 4, 2));
    const GDImage out = scene.Compose();
    REQUIRE(out.width == 32);
    REQUIRE(out.height == 16);
    CheckPixel(out, 0, 0, Clear);
    CheckPixel(out, 3, 5, Clear);
    CheckPixel(out, 4, 2, TestPixels::At(*picture, 0, 0));
    CheckPixel(out, 4 + 5, 2 + 6, TestPixels::At(*picture, 5, 6));
    CheckPixel(out, 12, 10, Clear);
    TestMixReference::Check("Single", out);
}

TEST_CASE("Layers are drawn back to front by ZIndex, equal values keep the tree order")
{
    Scene scene("MixZOrder");
    auto red = TestPixels::Solid(12, 12, Red);
    auto blue = TestPixels::Solid(12, 12, Blue);
    auto green = TestPixels::Solid(12, 12, Green);
    MixLayerPlan a = scene.Layer("Red", *red, 2, 2);
    a.layout.zIndex = 5;
    MixLayerPlan b = scene.Layer("Blue", *blue, 8, 2);
    b.layout.zIndex = 1;
    MixLayerPlan c = scene.Layer("Green", *green, 14, 2);
    c.layout.zIndex = 1;
    // Green overlaps Blue (same z, later in the tree: on top), Red (z 5) is above both.
    scene.Add(a);
    scene.Add(b);
    scene.Add(c);
    const GDImage out = scene.Compose();
    CheckPixel(out, 3, 3, Red);
    CheckPixel(out, 9, 3, Red);   // Red covers Blue where they overlap (x 8..13)
    CheckPixel(out, 15, 3, Green);
    CheckPixel(out, 13, 3, Red);  // x 13 is the last column of Red
    CheckPixel(out, 14, 3, Green);
    CheckPixel(out, 25, 3, Green);
    CheckPixel(out, 26, 3, Clear);
    TestMixReference::Check("ZOrder", out);
}

TEST_CASE("Layer opacity blends over what is below")
{
    Scene scene("MixOpacity");
    auto blue = TestPixels::Solid(16, 16, Blue);
    auto red = TestPixels::Solid(16, 16, Red);
    scene.Add(scene.Layer("Blue", *blue, 0, 0));
    MixLayerPlan top = scene.Layer("Red", *red, 8, 0);
    top.layout.opacity = 0.5;
    scene.Add(top);
    const GDImage out = scene.Compose();
    CheckPixel(out, 2, 5, Blue);
    CheckPixel(out, 12, 5, Color{128, 0, 128, 255}, 1);   // 50% red over blue
    CheckPixel(out, 20, 5, Color{255, 0, 0, 128}, 1);     // 50% red over nothing: half transparent red
    CheckPixel(out, 28, 5, Clear);
    TestMixReference::Check("Opacity", out);
}

TEST_CASE("FitWithin centres an aspect-fitted picture; Stretch fills the box")
{
    Scene scene("MixFit", 32, 16);
    auto wide = TestPixels::TwoHalves(8, 4, Red, Blue);
    MixLayerPlan fit = scene.Layer("Fit", *wide, 0, 0);
    fit.layout.sizeMode = SizeFitMode::FitWithin;
    fit.layout.fitWidth = 16;
    fit.layout.fitHeight = 16;
    fit.layout.anchorX = 0.25;
    fit.layout.anchorY = 0.5;
    fit.layout.originX = 0.5;
    fit.layout.originY = 0.5;
    scene.Add(fit);
    MixLayerPlan stretch = scene.Layer("Stretch", *wide, 0, 0);
    stretch.layout.sizeMode = SizeFitMode::Stretch;
    stretch.layout.fitWidth = 8;
    stretch.layout.fitHeight = 16;
    stretch.layout.anchorX = 0.75;
    stretch.layout.originX = 0.5;
    scene.Add(stretch);
    const GDImage out = scene.Compose();
    // Fit: 16 x 8 box centred on (8, 8): x 0..15, y 4..11.
    CheckPixel(out, 2, 6, Red);
    CheckPixel(out, 13, 9, Blue);
    CheckPixel(out, 2, 3, Clear);
    CheckPixel(out, 2, 12, Clear);
    // Stretch: 8 x 16 box centred on x = 24: x 20..27, the whole height.
    CheckPixel(out, 20, 0, Red);
    CheckPixel(out, 27, 15, Blue);
    CheckPixel(out, 19, 8, Clear);
    CheckPixel(out, 28, 8, Clear);
    TestMixReference::Check("Fit", out);
}

TEST_CASE("A picture enlarged to a box has no translucent border")
{
    Scene scene("MixEnlarge", 24, 16);
    auto small = TestPixels::Solid(2, 2, Green);
    MixLayerPlan layer = scene.Layer("Big", *small, 4, 0);
    layer.layout.sizeMode = SizeFitMode::Stretch;
    layer.layout.fitWidth = 16;
    layer.layout.fitHeight = 16;
    scene.Add(layer);
    const GDImage out = scene.Compose();
    for (int y = 0; y < 16; ++y)
        for (int x = 4; x < 20; ++x)
            REQUIRE(TestPixels::At(out, x, y).a == 255);
    CheckPixel(out, 3, 8, Clear);
    CheckPixel(out, 20, 8, Clear);
}

TEST_CASE("Rotation by 90 degrees about the pivot is exact")
{
    Scene scene("MixRotate90", 32, 32);
    auto bar = TestPixels::TwoHalves(16, 8, Red, Blue);
    MixLayerPlan layer = scene.Layer("Bar", *bar, 0, 0);
    layer.layout.anchorX = 0.5;
    layer.layout.anchorY = 0.5;
    layer.layout.originX = 0.5;
    layer.layout.originY = 0.5;
    layer.layout.rotation = 90;
    scene.Add(layer);
    const GDImage out = scene.Compose();
    // The 16 x 8 bar centred on (16, 16) turned clockwise: 8 wide (x 12..19), 16 high (y 8..23), the left (red) half on top.
    CheckPixel(out, 13, 9, Red);
    CheckPixel(out, 18, 14, Red);
    CheckPixel(out, 13, 18, Blue);
    CheckPixel(out, 18, 22, Blue);
    CheckPixel(out, 11, 16, Clear);
    CheckPixel(out, 20, 16, Clear);
    CheckPixel(out, 16, 7, Clear);
    CheckPixel(out, 16, 24, Clear);
    TestMixReference::Check("Rotate90", out);
}

TEST_CASE("Rotation by 30 degrees keeps the centre and antialiases the edge")
{
    Scene scene("MixRotate30", 32, 32);
    auto bar = TestPixels::TwoHalves(16, 8, Red, Blue);
    MixLayerPlan layer = scene.Layer("Bar", *bar, 0, 0);
    layer.layout.anchorX = 0.5;
    layer.layout.anchorY = 0.5;
    layer.layout.originX = 0.5;
    layer.layout.originY = 0.5;
    layer.layout.rotation = 30;
    scene.Add(layer);
    const GDImage out = scene.Compose();
    CheckPixel(out, 12, 14, Red, 1);   // left of the centre, on the red half
    CheckPixel(out, 20, 18, Blue, 1);  // right of the centre, on the blue half
    CheckPixel(out, 1, 1, Clear);
    CheckPixel(out, 30, 30, Clear);
    // The corner of the unrotated box (8, 12) is well outside the rotated bar (6 / 10 is further out).
    CheckPixel(out, 6, 10, Clear);
    TestMixReference::Check("Rotate30", out);
}

TEST_CASE("A nested layer that overflows its parent is drawn, clipped only by the canvas")
{
    Scene scene("MixNested", 32, 16);
    auto parentImage = TestPixels::Solid(8, 8, Red);
    auto childImage = TestPixels::Solid(8, 8, Blue);
    MixLayerPlan parent = scene.Layer("Parent", *parentImage, 20, 2);
    // The child sits at the parent's bottom-right corner, so it overflows the parent to the right and below; part of it is beyond the canvas.
    MixLayerPlan child = scene.Layer("Child", *childImage, 0, 0);
    child.layout.anchorX = 1.0;
    child.layout.anchorY = 1.0;
    child.layout.posX = -2;
    child.layout.posY = -2;
    parent.children.push_back(child);
    scene.Add(parent);
    const GDImage out = scene.Compose();
    CheckPixel(out, 21, 3, Red);
    // The child is at the parent's local (6, 6): canvas x 26..33, y 8..15; the parent covers x 20..27, y 2..9.
    CheckPixel(out, 25, 7, Red);
    CheckPixel(out, 27, 8, Blue);   // over the parent
    CheckPixel(out, 28, 9, Blue);   // outside the parent's box
    CheckPixel(out, 31, 15, Blue);  // the last pixel of the canvas
    CheckPixel(out, 30, 3, Clear);
    TestMixReference::Check("Nested", out);
}

TEST_CASE("A parent's opacity fades the flattened group and its rotation turns its children with it")
{
    SUBCASE("opacity")
    {
        Scene scene("MixGroupOpacity", 32, 16);
        auto parentImage = TestPixels::Solid(12, 12, Red);
        auto childImage = TestPixels::Solid(6, 6, Blue);
        MixLayerPlan parent = scene.Layer("Parent", *parentImage, 2, 2);
        parent.layout.opacity = 0.5;
        MixLayerPlan child = scene.Layer("Child", *childImage, 3, 3);
        parent.children.push_back(child);
        scene.Add(parent);
        const GDImage out = scene.Compose();
        // The group (red with a blue square on it) is faded as a whole: the blue square does not show the red below it.
        CheckPixel(out, 4, 4, Color{255, 0, 0, 128}, 1);
        CheckPixel(out, 7, 7, Color{0, 0, 255, 128}, 1);
        TestMixReference::Check("GroupOpacity", out);
    }
    SUBCASE("rotation")
    {
        Scene scene("MixGroupRotation", 32, 32);
        auto parentImage = TestPixels::Solid(16, 4, Red);
        auto childImage = TestPixels::Solid(4, 4, Blue);
        MixLayerPlan parent = scene.Layer("Parent", *parentImage, 0, 0);
        parent.layout.anchorX = 0.5;
        parent.layout.anchorY = 0.5;
        parent.layout.originX = 0.5;
        parent.layout.originY = 0.5;
        parent.layout.rotation = 90;
        // The child covers the right end of the parent: after the quarter turn the right end is at the bottom.
        MixLayerPlan child = scene.Layer("Child", *childImage, 0, 0);
        child.layout.anchorX = 1.0;
        child.layout.originX = 1.0;
        parent.children.push_back(child);
        scene.Add(parent);
        const GDImage out = scene.Compose();
        CheckPixel(out, 15, 10, Red);   // the top half of the turned bar
        CheckPixel(out, 15, 22, Blue);  // its bottom end
        CheckPixel(out, 10, 16, Clear);
        TestMixReference::Check("GroupRotation", out);
    }
}

TEST_CASE("A solid colour layer fills its box, with opacity and rotation")
{
    Scene scene("MixSolid", 32, 16);
    scene.Add(Scene::Solid("Back", Color{20, 20, 60, 255}, 0, 0, 32, 16));
    MixLayerPlan faded = Scene::Solid("Faded", Yellow, 4, 4, 8, 8);
    faded.layout.opacity = 0.5;
    scene.Add(faded);
    MixLayerPlan turned = Scene::Solid("Turned", Green, 0, 0, 8, 8);
    turned.layout.anchorX = 0.75;
    turned.layout.anchorY = 0.5;
    turned.layout.originX = 0.5;
    turned.layout.originY = 0.5;
    turned.layout.rotation = 45;
    scene.Add(turned);
    const GDImage out = scene.Compose();
    CheckPixel(out, 0, 0, Color{20, 20, 60, 255});
    CheckPixel(out, 31, 15, Color{20, 20, 60, 255});
    CheckPixel(out, 8, 8, Color{138, 138, 30, 255}, 1); // 50% yellow over (20, 20, 60)
    CheckPixel(out, 24, 8, Green, 1);                   // the centre of the turned square
    CheckPixel(out, 24, 1, Color{20, 20, 60, 255}, 1);  // above its tip (the tip reaches 5.66 above the centre (24, 8): y 2.3)
    TestMixReference::Check("Solid", out);
}

TEST_CASE("Image operations apply to the content before it is placed: clip, then resize")
{
    Scene scene("MixOps", 32, 16);
    auto gradient = TestPixels::Gradient(16, 16);
    MixLayerPlan layer = scene.Layer("Cropped", *gradient, 0, 0);
    MixOperation clip;
    clip.kind = MixOperation::Kind::Clip;
    clip.name = "Clip";
    clip.clipAnchor = ClipAnchor::TopLeft;
    clip.clipWidth = 8;
    clip.clipHeight = 8;
    MixOperation resize;
    resize.kind = MixOperation::Kind::Resize;
    resize.name = "Resize";
    resize.method = ResizeMethod::Uniform;
    resize.targetWidth = 16;
    layer.operations = {clip, resize};
    scene.Add(layer);
    const GDImage out = scene.Compose();
    // The top-left 8 x 8 of the gradient enlarged to 16 x 16: the corner pixel is the gradient's (0,0), the last is near the gradient's (7,7).
    CheckPixel(out, 0, 0, TestPixels::At(*gradient, 0, 0), 12);
    CheckPixel(out, 15, 15, TestPixels::At(*gradient, 7, 7), 12);
    CheckPixel(out, 16, 0, Clear);
    CheckPixel(out, 0, 15, TestPixels::At(*gradient, 0, 7), 12);
    TestMixReference::Check("Ops", out);
}

TEST_CASE("A layer partly outside the canvas is clipped by it")
{
    Scene scene("MixCanvasClip", 16, 16);
    auto red = TestPixels::Solid(12, 12, Red);
    scene.Add(scene.Layer("Left", *red, -6, 2));
    auto blue = TestPixels::Solid(12, 12, Blue);
    scene.Add(scene.Layer("Right", *blue, 10, 8));
    const GDImage out = scene.Compose();
    CheckPixel(out, 0, 2, Red);
    CheckPixel(out, 5, 13, Red);
    CheckPixel(out, 6, 5, Clear);
    CheckPixel(out, 15, 15, Blue);
    CheckPixel(out, 10, 8, Blue);
    CheckPixel(out, 9, 8, Clear);
    TestMixReference::Check("CanvasClip", out);
}

TEST_CASE("Nearest keeps hard edges, Bilinear blends")
{
    Scene scene("MixFilter", 32, 8);
    auto two = TestPixels::TwoHalves(2, 1, Red, Blue);
    MixLayerPlan nearest = scene.Layer("Nearest", *two, 0, 0);
    nearest.layout.sizeMode = SizeFitMode::Stretch;
    nearest.layout.fitWidth = 16;
    nearest.layout.fitHeight = 8;
    nearest.filter = TextureFilterMode::Nearest;
    scene.Add(nearest);
    MixLayerPlan smooth = scene.Layer("Smooth", *two, 16, 0);
    smooth.layout.sizeMode = SizeFitMode::Stretch;
    smooth.layout.fitWidth = 16;
    smooth.layout.fitHeight = 8;
    scene.Add(smooth);
    const GDImage out = scene.Compose();
    CheckPixel(out, 7, 3, Red);
    CheckPixel(out, 8, 3, Blue);
    const Color between = TestPixels::At(out, 24 - 1, 3);
    CHECK(between.r > 0);
    CHECK(between.b > 0);
    TestMixReference::Check("Filter", out);
}

TEST_CASE("The placed geometry reports every layer on the canvas")
{
    Scene scene("MixGeometry", 64, 32);
    auto image = TestPixels::Solid(16, 8, Red);
    MixLayerPlan top = scene.Layer("Top", *image, 0, 0);
    top.layout.anchorX = 0.5;
    top.layout.anchorY = 0.5;
    top.layout.originX = 0.5;
    top.layout.originY = 0.5;
    top.layout.rotation = 90;
    MixLayerPlan nested = scene.Layer("Nested", *TestPixels::Solid(4, 4, Blue), 0, 0);
    top.children.push_back(nested);
    scene.Add(top);
    MixLayerPlan hidden = scene.Layer("Hidden", *image, 0, 0);
    hidden.layout.visible = false;
    scene.Add(hidden);
    auto result = MixCompositor::Compose(scene.Plan());
    REQUIRE(result.has_value());
    REQUIRE(result->layers.size() == 2);
    const MixPlacedLayer& placedTop = result->layers[0];
    CHECK(placedTop.name == "Top");
    CHECK(placedTop.depth == 0);
    CHECK(placedTop.parent == -1);
    CHECK(placedTop.left == doctest::Approx(24.0));
    CHECK(placedTop.top == doctest::Approx(12.0));
    CHECK(placedTop.width == doctest::Approx(16.0));
    CHECK(placedTop.height == doctest::Approx(8.0));
    CHECK(placedTop.rotation == doctest::Approx(90.0));
    CHECK(placedTop.pivotX == doctest::Approx(8.0));
    CHECK(placedTop.pivotY == doctest::Approx(4.0));
    // The unrotated corners (24,12) (40,12) (40,20) (24,20) turned about (32, 16): (36,8) (36,24) (28,24) (28,8).
    CHECK(placedTop.corners[0].x == doctest::Approx(36.0));
    CHECK(placedTop.corners[0].y == doctest::Approx(8.0));
    CHECK(placedTop.corners[2].x == doctest::Approx(28.0));
    CHECK(placedTop.corners[2].y == doctest::Approx(24.0));
    const MixPlacedLayer& placedNested = result->layers[1];
    CHECK(placedNested.depth == 1);
    CHECK(placedNested.parent == 0);
    CHECK(placedNested.totalRotation == doctest::Approx(90.0));
    // The nested box (0,0)-(4,4) in the parent's coordinates turned with the parent: its top-left corner is at (36, 8).
    CHECK(placedNested.corners[0].x == doctest::Approx(36.0));
    CHECK(placedNested.corners[0].y == doctest::Approx(8.0));
}

TEST_CASE("A missing file, an undecodable file and the pixel limits are Errors that name the layer")
{
    Scene scene("MixErrors", 16, 16);
    auto red = TestPixels::Solid(8, 8, Red);
    MixLayerPlan good = scene.Layer("Good", *red, 0, 0);
    scene.Add(good);
    SUBCASE("a file that is not an image")
    {
        MixLayerPlan bad = scene.Layer("Broken", *red, 0, 0);
        {
            std::ofstream out(bad.source.file, std::ios::binary | std::ios::trunc);
            out << "this is not a picture";
        }
        scene.Add(bad);
        auto result = MixCompositor::Compose(scene.Plan());
        REQUIRE_FALSE(result.has_value());
        CHECK(std::string(result.error().Message()).find("Broken") != std::string::npos);
    }
    SUBCASE("a file that vanished after the plan was made")
    {
        MixLayerPlan gone = scene.Layer("Gone", *red, 0, 0);
        std::filesystem::remove(gone.source.file);
        scene.Add(gone);
        auto result = MixCompositor::Compose(scene.Plan());
        REQUIRE_FALSE(result.has_value());
        CHECK(std::string(result.error().Message()).find("Gone") != std::string::npos);
    }
    SUBCASE("a source with more pixels than the limit")
    {
        MixComposeOptions options;
        options.maxSourcePixels = 16;
        auto result = MixCompositor::Compose(scene.Plan(), options);
        REQUIRE_FALSE(result.has_value());
        CHECK(std::string(result.error().Message()).find("Good") != std::string::npos);
    }
    SUBCASE("a canvas over the limit")
    {
        MixComposeOptions options;
        options.maxCanvasPixels = 100;
        CHECK_FALSE(MixCompositor::Compose(scene.Plan(), options).has_value());
    }
    SUBCASE("no active level says what is missing")
    {
        scene.Plan().activeLevel = -1;
        scene.Plan().levels[0].complete = false;
        scene.Plan().levels[0].missing = {"Logo: Clear Logo Source has no image"};
        auto result = MixCompositor::Compose(scene.Plan());
        REQUIRE_FALSE(result.has_value());
        CHECK(std::string(result.error().Message()).find("Clear Logo Source has no image") != std::string::npos);
    }
}

TEST_CASE("An editor preview of an incomplete level draws what it has")
{
    Scene scene("MixPreview", 16, 16);
    auto red = TestPixels::Solid(8, 8, Red);
    scene.Add(scene.Layer("Here", *red, 0, 0));
    MixLayerPlan missing;
    missing.name = "Missing";
    missing.source.kind = MixSourcePlan::Kind::GameMedia;
    missing.source.label = "Clear Logo Source";
    missing.source.reason = "no image scraped";
    missing.layout.sizeMode = SizeFitMode::Stretch;
    missing.layout.fitWidth = 4;
    missing.layout.fitHeight = 4;
    scene.Add(missing);
    scene.Plan().levels[0].complete = false;
    scene.Plan().activeLevel = -1;
    MixComposeOptions options;
    options.skipMissing = true;
    auto result = MixCompositor::ComposeLevel(scene.Plan(), 0, options);
    REQUIRE(result.has_value());
    CheckPixel(*result->image, 2, 2, Red);
    REQUIRE(result->layers.size() == 2);
    CHECK_FALSE(result->layers[1].drawn);
    CHECK(result->layers[1].width == doctest::Approx(4.0));
    CHECK_FALSE(MixCompositor::ComposeLevel(scene.Plan(), 0).has_value());
}
