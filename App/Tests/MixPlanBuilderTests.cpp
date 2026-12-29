// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/ImageTransform.h"
#include "GDRegistry.h"
#include "Imaging/MixPlanBuilder.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;

namespace
{

constexpr Color Red{255, 0, 0, 255};

std::string Join(const std::vector<std::string>& lines)
{
    std::string text;
    for (const std::string& line : lines)
        text += line + "\n";
    return text;
}

bool Contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

template <class T>
T* AddOp(GenericData::GDItem& parent, const std::string& name)
{
    auto op = GenericData::GDRegistry::Instance().Create<T>(GenericData::CreateMode::New);
    op->SetName(name);
    T* raw = op.get();
    REQUIRE(parent.AddChild(std::move(op)).has_value());
    return raw;
}

// A mix for the Media tab comparison: one layer per kind of source.
struct Marquee
{
    explicit Marquee(const std::string& name) : fixture(name)
    {
        game = fixture.AddGame("Mystic Quest");
        logoSlot = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo);
        logoSource = fixture.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        mix = fixture.AddMix("Marquee Mix", 64, 16);
        logo = fixture.AddLayer(*mix, "Logo", logoSource);
        fixture.AddMixConfig("Marquee", "marquee", mix);
    }

    TestMixFixture fixture;
    RetroGame* game = nullptr;
    ScraperGameMediaConfig* logoSlot = nullptr;
    MixGameMediaSource* logoSource = nullptr;
    MixImage* mix = nullptr;
    MixLayer* logo = nullptr;
};

} // namespace

TEST_CASE("A layer shows exactly what the Media tab shows for its mix input")
{
    Marquee m("MixPlanMediaTab");
    const auto file = m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    REQUIRE(plan.levels.size() == 1);
    REQUIRE(plan.levels[0].layers.size() == 1);
    const MixSourcePlan& source = plan.levels[0].layers[0].source;

    ScrapedSlotResolver resolver(m.fixture.Document());
    const ResolvedSlots resolved = resolver.ResolveGame(*m.game);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, m.logoSource->Id());
    REQUIRE(slot != nullptr);
    CHECK(slot->resolved);
    CHECK(source.kind == MixSourcePlan::Kind::GameMedia);
    CHECK(source.exists == slot->resolved);
    CHECK(source.file == slot->file);
    CHECK(source.file.lexically_normal() == file.lexically_normal());
    CHECK(source.fileSize > 0);
    CHECK(plan.levels[0].complete);
    CHECK(plan.activeLevel == 0);
    CHECK(plan.gameName == "Mystic Quest");
    CHECK(plan.systemId == "snes");
    CHECK(plan.warnings.empty());
}

TEST_CASE("A layer that refers to an ordinary game slot shows that slot's image")
{
    Marquee m("MixPlanOrdinarySlot");
    TestValues::SetReference(*m.logo, "MediaConfig", *m.logoSlot);
    const auto file = m.fixture.GiveGameImage(*m.game, *m.logoSlot, GameImageMediaType::ClearLogo, 8, 4, Red);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    const MixSourcePlan& source = plan.levels[0].layers[0].source;
    CHECK(source.exists);
    CHECK(source.file.lexically_normal() == file.lexically_normal());
    CHECK(plan.activeLevel == 0);
}

TEST_CASE("An embedded source wins over the MediaConfig reference, and the first embedded source wins")
{
    Marquee m("MixPlanEmbedded");
    MixGameMediaSource* embedded = m.fixture.AddEmbeddedGameSource(*m.logo, "Own Source", GameImageMediaType::BoxFront);
    m.fixture.AddEmbeddedGameSource(*m.logo, "Second Source", GameImageMediaType::BoxBack);
    const auto shared = m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
    const auto own = m.fixture.GiveGameImage(*m.game, *embedded, GameImageMediaType::BoxFront, 6, 6, Red);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    const MixSourcePlan& source = plan.levels[0].layers[0].source;
    CHECK(source.configName == "Own Source");
    CHECK(source.file.lexically_normal() == own.lexically_normal());
    CHECK(source.file.lexically_normal() != shared.lexically_normal());
    const std::string warnings = Join(plan.warnings);
    CHECK(Contains(warnings, "2 embedded sources"));
    CHECK(Contains(warnings, "embedded source wins"));
}

TEST_CASE("A static image resolves under the project folder and a system source through the system's media")
{
    Marquee m("MixPlanStaticSystem");
    TestMixFixture::WritePng(m.fixture.ProjectFolder() / "frames" / "frame.png", 4, 4, Red);
    auto* fixed = m.fixture.AddStaticImage("Frame", "frames/frame.png");
    auto* missingStatic = m.fixture.AddStaticImage("Gone", "frames/gone.png");
    auto* systemSource = m.fixture.AddSharedSystemSource("System Logo Source", SystemImageMediaType::SystemLogo);
    m.fixture.AddLayer(*m.mix, "Frame", fixed);
    m.fixture.AddLayer(*m.mix, "Gone", missingStatic);
    m.fixture.AddLayer(*m.mix, "System", systemSource);
    const auto systemFile = m.fixture.GiveSystemImage(*m.fixture.snes, SystemImageMediaType::SystemLogo, 4, 4, Red);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    const auto& layers = plan.levels[0].layers;
    REQUIRE(layers.size() == 4);
    CHECK(layers[1].source.kind == MixSourcePlan::Kind::StaticImage);
    CHECK(layers[1].source.exists);
    CHECK(layers[1].source.file.lexically_normal() == (m.fixture.ProjectFolder() / "frames" / "frame.png").lexically_normal());
    CHECK_FALSE(layers[2].source.exists);
    CHECK(layers[3].source.kind == MixSourcePlan::Kind::SystemMedia);
    CHECK(layers[3].source.exists);
    CHECK(layers[3].source.file.lexically_normal() == systemFile.lexically_normal());
    // The logo layer has no image and the missing static image blocks too.
    CHECK_FALSE(plan.levels[0].complete);
    CHECK(plan.levels[0].missing.size() == 2);
}

TEST_CASE("The level rule: complete, a hidden layer is exempt, a nested layer blocks, a colour never blocks")
{
    Marquee m("MixPlanLevelRule");
    auto* second = m.fixture.AddSharedGameSource("Second Source", GameImageMediaType::BoxFront);
    MixLayer* nested = m.fixture.AddLayer(*m.logo, "Shine", second);
    MixPlanBuilder builder(m.fixture.Document());

    SUBCASE("nothing scraped: the level is incomplete and says what is missing")
    {
        const MixPlan plan = builder.Build(*m.mix, m.game);
        CHECK_FALSE(plan.levels[0].complete);
        CHECK(plan.activeLevel == -1);
        REQUIRE(plan.levels[0].missing.size() == 2);
        CHECK(Contains(plan.levels[0].missing[0], "Logo Source"));
        CHECK(Contains(plan.levels[0].missing[1], "Second Source"));
        CHECK(Contains(plan.WhyNoLevel(), "Marquee Mix"));
        CHECK(Contains(plan.WhyNoLevel(), "Mystic Quest"));
    }
    SUBCASE("the logo is there but the nested layer's image is not")
    {
        m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
        const MixPlan plan = builder.Build(*m.mix, m.game);
        CHECK_FALSE(plan.levels[0].complete);
        REQUIRE(plan.levels[0].missing.size() == 1);
        CHECK(Contains(plan.levels[0].missing[0], "Shine"));
    }
    SUBCASE("a hidden layer is exempt, with what is nested in it")
    {
        TestValues::SetBool(*nested->Display(), "Visible", false);
        m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
        const MixPlan plan = builder.Build(*m.mix, m.game);
        CHECK(plan.levels[0].complete);
        TestValues::SetBool(*nested->Display(), "Visible", true);
        TestValues::SetBool(*m.logo->Display(), "Visible", false);
        const MixPlan hiddenParent = builder.Build(*m.mix, m.game);
        CHECK(hiddenParent.levels[0].complete);
    }
    SUBCASE("a solid colour layer never blocks, even with a missing source")
    {
        TestValues::SetEnum(*nested, "Kind", "SolidColor");
        m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
        const MixPlan plan = builder.Build(*m.mix, m.game);
        CHECK(plan.levels[0].complete);
    }
    SUBCASE("a group layer without a source never blocks")
    {
        m.fixture.AddLayer(*m.mix, "Group");
        m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
        const MixPlan plan = builder.Build(*m.mix, m.game);
        // The nested layer of the logo still blocks; remove it by hiding it.
        CHECK_FALSE(plan.levels[0].complete);
        TestValues::SetBool(*nested->Display(), "Visible", false);
        CHECK(builder.Build(*m.mix, m.game).levels[0].complete);
    }
}

TEST_CASE("The first complete level is active: the mix, else a fallback, else none")
{
    Marquee m("MixPlanFallback");
    MixImageFallback* plain = m.fixture.AddFallback(*m.mix, "Plain", 32, 8);
    auto* second = m.fixture.AddSharedGameSource("Second Source", GameImageMediaType::BoxFront);
    m.fixture.AddLayer(*plain, "Box", second);
    auto* last = m.fixture.AddFallback(*m.mix, "Colour only", 16, 16);
    MixLayer* colour = m.fixture.AddLayer(*last, "Colour");
    TestValues::SetEnum(*colour, "Kind", "SolidColor");
    MixPlanBuilder builder(m.fixture.Document());

    // Nothing but the colour fallback is complete.
    MixPlan plan = builder.Build(*m.mix, m.game);
    REQUIRE(plan.levels.size() == 3);
    CHECK(plan.activeLevel == 2);
    CHECK(plan.levels[2].canvasWidth == 16);

    m.fixture.GiveGameImage(*m.game, *second, GameImageMediaType::BoxFront, 4, 4, Red);
    plan = builder.Build(*m.mix, m.game);
    CHECK(plan.activeLevel == 1);
    CHECK(plan.levels[1].canvasWidth == 32);

    m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
    plan = builder.Build(*m.mix, m.game);
    CHECK(plan.activeLevel == 0);

    // A mix without a complete level at all.
    TestValues::SetEnum(*colour, "Kind", "Media");
    auto* nothing = m.fixture.AddSharedGameSource("Nothing", GameImageMediaType::FanartBackground);
    TestValues::SetReference(*colour, "MediaConfig", *nothing);
    std::filesystem::remove(m.fixture.cacheRoot / "snes" / "Mystic Quest" / "Logo Source.png");
    std::filesystem::remove(m.fixture.cacheRoot / "snes" / "Mystic Quest" / "Second Source.png");
    plan = builder.Build(*m.mix, m.game);
    CHECK(plan.activeLevel == -1);
    CHECK_FALSE(plan.HasActiveLevel());
    CHECK(Contains(plan.WhyNoLevel(), "Plain"));
}

TEST_CASE("With no game only system and static sources can resolve")
{
    Marquee m("MixPlanNoGame");
    TestMixFixture::WritePng(m.fixture.ProjectFolder() / "frame.png", 4, 4, Red);
    auto* fixed = m.fixture.AddStaticImage("Frame", "frame.png");
    MixImageFallback* staticOnly = m.fixture.AddFallback(*m.mix, "Static only", 8, 8);
    m.fixture.AddLayer(*staticOnly, "Frame", fixed);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, nullptr, m.fixture.snes);
    CHECK(plan.gameName.empty());
    CHECK(plan.systemId == "snes");
    CHECK_FALSE(plan.levels[0].complete);
    CHECK(Contains(Join(plan.levels[0].missing), "no game"));
    CHECK(plan.activeLevel == 1);
}

TEST_CASE("The layer values and the image operations are read in order")
{
    Marquee m("MixPlanValues");
    auto* clip = m.fixture.AddLayer(*m.mix, "Holder");
    (void)clip;
    TestValues::SetVector2(*m.logo->Transform(), "Pos", 3.0f, 4.0f);
    TestValues::SetVector2(*m.logo->Transform(), "Anchor", 0.5f, 1.0f);
    TestValues::SetEnum(*m.logo->Transform(), "SizeMode", "FitWithin");
    TestValues::SetVector2(*m.logo->Transform(), "FitSize", 100.0f, 50.0f);
    TestValues::SetFloat(*m.logo->Display(), "ZIndex", 7.0f);
    TestValues::SetFloat(*m.logo->Display(), "Opacity", 0.25f);
    TestValues::SetEnum(*m.logo, "TextureFilter", "Nearest");
    // Children of a layer in the model: a clip, then a resize.
    auto* clipOp = AddOp<ImageClip>(*m.logo, "Clip");
    auto* resizeOp = AddOp<ImageResize>(*m.logo, "Resize");
    auto* transformOp = AddOp<ImageTransform>(*m.logo, "Turn");
    TestValues::SetEnum(*clipOp, "Anchor", "TopRight");
    TestValues::SetVector2(*clipOp, "Size", 5.0f, 6.0f);
    TestValues::SetInt(*resizeOp, "TargetWidth", 40);
    TestValues::SetEnum(*resizeOp, "Method", "Horizontal");
    TestValues::SetFloat(*transformOp, "Rotation", 15.0f);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    const MixLayerPlan& layer = plan.levels[0].layers[0];
    CHECK(layer.layout.posX == doctest::Approx(3.0));
    CHECK(layer.layout.anchorX == doctest::Approx(0.5));
    CHECK(layer.layout.sizeMode == SizeFitMode::FitWithin);
    CHECK(layer.layout.fitWidth == doctest::Approx(100.0));
    CHECK(layer.layout.zIndex == doctest::Approx(7.0));
    CHECK(layer.layout.opacity == doctest::Approx(0.25));
    CHECK(layer.filter == TextureFilterMode::Nearest);
    REQUIRE(layer.operations.size() == 3);
    CHECK(layer.operations[0].kind == MixOperation::Kind::Clip);
    CHECK(layer.operations[0].clipAnchor == ClipAnchor::TopRight);
    CHECK(layer.operations[0].clipWidth == doctest::Approx(5.0));
    CHECK(layer.operations[1].kind == MixOperation::Kind::Resize);
    CHECK(layer.operations[1].method == ResizeMethod::Horizontal);
    CHECK(layer.operations[1].targetWidth == 40);
    CHECK(layer.operations[2].kind == MixOperation::Kind::Transform);
    CHECK(layer.operations[2].rotation == doctest::Approx(15.0));
}

TEST_CASE("Structural warnings: no source and no children, a canvas below 1, a missing mix")
{
    Marquee m("MixPlanWarnings");
    m.fixture.AddLayer(*m.mix, "Empty");
    TestValues::SetVector2(*m.mix, "CanvasPixelSize", 0.0f, 16.0f);
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    const std::string warnings = Join(plan.warnings);
    CHECK(Contains(warnings, "Empty: shows nothing"));
    CHECK(Contains(warnings, "smaller than 1 pixel"));
    CHECK_FALSE(plan.levels[0].complete);

    auto* config = m.fixture.AddMixConfig("No Mix", "none", nullptr);
    const MixPlan none = builder.Build(*config, *m.fixture.ScrapedOf(*m.game));
    CHECK(none.levels.empty());
    CHECK(Contains(Join(none.warnings), "has no Mix"));
}

TEST_CASE("Building the plans of many games with one builder reads the model without changing it")
{
    Marquee m("MixPlanUnchanged");
    m.fixture.GiveGameImage(*m.game, *m.logoSource, GameImageMediaType::ClearLogo, 8, 4, Red);
    m.fixture.project.Save();
    MixPlanBuilder builder(m.fixture.Document());
    for (int i = 0; i < 20; ++i)
        (void)builder.Build(*m.mix, m.game);
    CHECK_FALSE(m.fixture.Document().IsDirty());
    CHECK_FALSE(m.fixture.project.Stack().CanUndo());
}

TEST_CASE("A layer that refers to a video or manual slot is unusable with a reason, and the mix does not complete")
{
    Marquee m("MixPlanVideoSlot");
    ScraperGameMediaConfig* videoSlot = m.fixture.AddSlot("Video", GameImageMediaType::Video);
    TestValues::SetReference(*m.logo, "MediaConfig", *videoSlot);
    m.fixture.GiveGameFile(*m.game, *videoSlot, GameImageMediaType::Video, "mp4", std::string("\0\0\0\x18" "ftypmp42\0\0\0\0", 16) + "video");
    MixPlanBuilder builder(m.fixture.Document());
    const MixPlan plan = builder.Build(*m.mix, m.game);
    REQUIRE(plan.levels.size() == 1);
    const MixSourcePlan& source = plan.levels[0].layers[0].source;
    CHECK(source.kind == MixSourcePlan::Kind::Unusable);
    CHECK_FALSE(source.exists);
    CHECK(Contains(source.reason, "not a picture"));
    CHECK_FALSE(plan.levels[0].complete);
}
