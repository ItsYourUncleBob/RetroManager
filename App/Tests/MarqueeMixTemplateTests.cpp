// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/MixData.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "GDRegistry.h"
#include "Imaging/MarqueeMixTemplate.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixPlanBuilder.h"
#include "Support/TestMixFixture.h"
#include "Support/TestPixels.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace
{

template <class T>
T* Named(GDItem& parent, const std::string& name)
{
    for (const auto& child : parent.Children())
        if (child->Name() == name)
            if (T* found = dynamic_cast<T*>(child.get()))
                return found;
    return nullptr;
}

template <class T>
T* FirstOf(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    return nullptr;
}

struct Marquee
{
    explicit Marquee(const std::string& name) : fixture(name)
    {
        game = fixture.AddGame("Mystic Quest");
        auto* root = fixture.Document().Root();
        scraper = FirstOf<ScraperData>(*root);
        mixData = FirstOf<MixData>(*scraper);
        sources = FirstOf<MixMediaSources>(*mixData);
    }

    std::expected<MarqueeMixResult, Error> Add() { return MarqueeMixTemplate::Add(fixture.Document(), fixture.project.Stack()); }

    MixGameMediaSource* Source(const std::string& name) { return Named<MixGameMediaSource>(*sources, name); }
    ScraperGameMixConfig* Config() { return Named<ScraperGameMixConfig>(*fixture.gameConfig, "Marquee"); }

    MixPlan Plan()
    {
        MixPlanBuilder builder(fixture.Document());
        return builder.Build(*Config(), *fixture.ScrapedOf(*game));
    }

    TestMixFixture fixture;
    RetroGame* game = nullptr;
    ScraperData* scraper = nullptr;
    MixData* mixData = nullptr;
    MixMediaSources* sources = nullptr;
};

} // namespace

TEST_CASE("Add Marquee Mix makes the three sources, the mix with its two fallbacks and the configuration")
{
    Marquee m("MarqueeStructure");
    const std::size_t count = m.fixture.project.Stack().Count();
    auto added = m.Add();
    REQUIRE_MESSAGE(added.has_value(), std::string(added ? "" : added.error().Message()));
    CHECK(added->mixName == "Marquee Mix");
    CHECK(added->configAdded);
    CHECK(added->configName == "Marquee");
    CHECK(added->gameConfigName == "Games");
    CHECK(added->notes.empty());
    CHECK(m.fixture.project.Stack().Count() == count + 1);
    CHECK(m.fixture.project.Stack().UndoText().find("Add Marquee Mix") != std::string::npos);

    MixGameMediaSource* marquee = m.Source("Marquee Source");
    MixGameMediaSource* logo = m.Source("Logo Source");
    MixGameMediaSource* fanArt = m.Source("Fan Art Source");
    REQUIRE(marquee != nullptr);
    REQUIRE(logo != nullptr);
    REQUIRE(fanArt != nullptr);
    CHECK(marquee->MediaType() == GameImageMediaType::Marquee);
    CHECK(marquee->Source() == ImageSource::PixelcadeOnly);
    REQUIRE(marquee->Children().size() == 1);
    CHECK(dynamic_cast<ScraperGameMediaFallback*>(marquee->Children()[0].get())->MediaType() == GameImageMediaType::Marquee);
    CHECK(dynamic_cast<ScraperGameMediaFallback*>(marquee->Children()[0].get())->Source() == ImageSource::Any);
    CHECK(logo->MediaType() == GameImageMediaType::ClearLogo);
    CHECK(logo->Children().size() == 2);
    CHECK(fanArt->MediaType() == GameImageMediaType::FanartBackground);
    REQUIRE(fanArt->Children().size() == 1);
    CHECK(dynamic_cast<ScraperGameMediaFallback*>(fanArt->Children()[0].get())->MediaType() == GameImageMediaType::Screenshot);

    MixImage* mix = Named<MixImage>(*m.mixData, "Marquee Mix");
    REQUIRE(mix != nullptr);
    CHECK(mix->Id() == added->mixId);
    CHECK(mix->CanvasPixelSize().x == 1920.0f);
    CHECK(mix->CanvasPixelSize().y == 360.0f);
    MixLayer* layer = Named<MixLayer>(*mix, "Marquee");
    REQUIRE(layer != nullptr);
    CHECK(layer->MediaConfigRef().id == marquee->Id());
    CHECK(layer->Transform()->SizeMode() == SizeFitMode::Stretch);
    CHECK(layer->Transform()->FitSize().x == 1920.0f);
    CHECK(layer->Transform()->FitSize().y == 360.0f);

    auto* overFanArt = Named<MixImageFallback>(*mix, "Logo over fan art");
    REQUIRE(overFanArt != nullptr);
    CHECK(overFanArt->CanvasPixelSize().x == 1920.0f);
    MixLayer* background = Named<MixLayer>(*overFanArt, "Background");
    REQUIRE(background != nullptr);
    CHECK(background->MediaConfigRef().id == fanArt->Id());
    auto* resize = FirstOf<ImageResize>(*background);
    REQUIRE(resize != nullptr);
    CHECK(resize->Method() == ResizeMethod::Uniform);
    CHECK(resize->TargetWidth() == 1920);
    auto* clip = FirstOf<ImageClip>(*background);
    REQUIRE(clip != nullptr);
    CHECK(clip->Anchor() == ClipAnchor::Center);
    CHECK(clip->Size().x == 1920.0f);
    CHECK(clip->Size().y == 360.0f);
    // The resize comes before the clip (the operations run in order).
    CHECK(background->Children()[0].get() == resize);
    MixLayer* shade = Named<MixLayer>(*overFanArt, "Shade");
    REQUIRE(shade != nullptr);
    CHECK(shade->Kind() == MixLayerKind::SolidColor);
    CHECK(shade->Display()->Opacity() == doctest::Approx(0.35f));
    MixLayer* fanLogo = Named<MixLayer>(*overFanArt, "Logo");
    REQUIRE(fanLogo != nullptr);
    CHECK(fanLogo->MediaConfigRef().id == logo->Id());
    CHECK(fanLogo->Transform()->SizeMode() == SizeFitMode::FitWithin);
    CHECK(fanLogo->Transform()->FitSize().x == 1500.0f);
    CHECK(fanLogo->Transform()->FitSize().y == 300.0f);
    CHECK(fanLogo->Transform()->Anchor().x == 0.5f);
    CHECK(fanLogo->Transform()->Origin().y == 0.5f);

    auto* overColour = Named<MixImageFallback>(*mix, "Logo over colour");
    REQUIRE(overColour != nullptr);
    REQUIRE(Named<MixLayer>(*overColour, "Background") != nullptr);
    CHECK(Named<MixLayer>(*overColour, "Background")->Kind() == MixLayerKind::SolidColor);
    REQUIRE(Named<MixLayer>(*overColour, "Logo") != nullptr);

    ScraperGameMixConfig* config = m.Config();
    REQUIRE(config != nullptr);
    CHECK(config->Id() == added->configId);
    CHECK(config->OutputTag() == "marquee");
    CHECK(config->MixRef().id == mix->Id());
}

TEST_CASE("One undo takes out everything the command added, and redo puts it back")
{
    Marquee m("MarqueeUndo");
    const std::size_t sources = m.sources->Children().size();
    const std::size_t mixes = m.mixData->Children().size();
    const std::size_t configs = m.fixture.gameConfig->Children().size();
    REQUIRE(m.Add().has_value());
    CHECK(m.sources->Children().size() == sources + 3);
    CHECK(m.mixData->Children().size() == mixes + 1);
    CHECK(m.fixture.gameConfig->Children().size() == configs + 1);
    m.fixture.project.Stack().Undo();
    CHECK(m.sources->Children().size() == sources);
    CHECK(m.mixData->Children().size() == mixes);
    CHECK(m.fixture.gameConfig->Children().size() == configs);
    m.fixture.project.Stack().Redo();
    CHECK(m.sources->Children().size() == sources + 3);
    CHECK(m.Config() != nullptr);
    CHECK(m.Config()->MixRef().id == Named<MixImage>(*m.mixData, "Marquee Mix")->Id());
}

TEST_CASE("The plan builder finds the level the game has the pictures for")
{
    Marquee m("MarqueeLevels");
    REQUIRE(m.Add().has_value());
    MixGameMediaSource* marquee = m.Source("Marquee Source");
    MixGameMediaSource* logo = m.Source("Logo Source");
    MixGameMediaSource* fanArt = m.Source("Fan Art Source");

    SUBCASE("nothing: no level")
    {
        const MixPlan plan = m.Plan();
        CHECK_FALSE(plan.HasActiveLevel());
        CHECK(plan.levels.size() == 3);
    }
    SUBCASE("a logo only: the second fallback")
    {
        m.fixture.GiveGameImage(*m.game, *logo, GameImageMediaType::ClearLogo, 400, 100, Color{0, 0, 255, 255});
        const MixPlan plan = m.Plan();
        REQUIRE(plan.HasActiveLevel());
        CHECK(plan.activeLevel == 2);
        CHECK(plan.Active()->name == "Logo over colour");
        auto composed = MixCompositor::Compose(plan);
        REQUIRE(composed.has_value());
        CHECK(composed->image->width == 1920);
        CHECK(composed->image->height == 360);
        const Color corner = TestPixels::At(*composed->image, 4, 4);
        CHECK(corner.r == 24);
        CHECK(corner.b == 28);
        const Color middle = TestPixels::At(*composed->image, 960, 180);
        CHECK(middle.b == 255);
        CHECK(middle.r == 0);
        // The logo is 400 x 100 fitted into 1500 x 300: 1200 x 300, centred.
        CHECK(TestPixels::At(*composed->image, 960 - 590, 180).b == 255);
        CHECK(TestPixels::At(*composed->image, 960 - 610, 180).b == 28);
    }
    SUBCASE("a logo and fan art: the first fallback, the fan art shaded under the logo")
    {
        m.fixture.GiveGameImage(*m.game, *logo, GameImageMediaType::ClearLogo, 400, 100, Color{0, 0, 255, 255});
        m.fixture.GiveGameImage(*m.game, *fanArt, GameImageMediaType::FanartBackground, 1920, 1080, Color{0, 200, 0, 255});
        const MixPlan plan = m.Plan();
        REQUIRE(plan.HasActiveLevel());
        CHECK(plan.activeLevel == 1);
        CHECK(plan.Active()->name == "Logo over fan art");
        auto composed = MixCompositor::Compose(plan);
        REQUIRE(composed.has_value());
        CHECK(composed->image->width == 1920);
        CHECK(composed->image->height == 360);
        const Color corner = TestPixels::At(*composed->image, 4, 4);
        // 200 green under 35% black: about 130.
        CHECK(corner.g >= 125);
        CHECK(corner.g <= 135);
        CHECK(corner.r == 0);
        CHECK(TestPixels::At(*composed->image, 960, 180).b == 255);
    }
    SUBCASE("a Pixelcade marquee: the first level, the marquee stretched over the canvas")
    {
        m.fixture.GiveGameImage(*m.game, *marquee, GameImageMediaType::Marquee, 192, 36, Color{200, 0, 0, 255});
        m.fixture.GiveGameImage(*m.game, *logo, GameImageMediaType::ClearLogo, 400, 100, Color{0, 0, 255, 255});
        const MixPlan plan = m.Plan();
        REQUIRE(plan.HasActiveLevel());
        CHECK(plan.activeLevel == 0);
        auto composed = MixCompositor::Compose(plan);
        REQUIRE(composed.has_value());
        CHECK(composed->image->width == 1920);
        CHECK(composed->image->height == 360);
        CHECK(TestPixels::At(*composed->image, 4, 4).r == 200);
        CHECK(TestPixels::At(*composed->image, 960, 180).r == 200);
        CHECK(TestPixels::At(*composed->image, 1915, 355).r == 200);
    }
}

TEST_CASE("The tag marquee is published once; a second Add Marquee Mix does not add a second configuration, and names get a number")
{
    Marquee m("MarqueeTwice");
    REQUIRE(m.Add().has_value());
    auto second = m.Add();
    REQUIRE(second.has_value());
    CHECK_FALSE(second->configAdded);
    CHECK(second->mixName == "Marquee Mix 2");
    REQUIRE(second->notes.size() == 1);
    CHECK(second->notes[0].find("already published by Marquee") != std::string::npos);
    CHECK(m.Source("Marquee Source 2") != nullptr);
    CHECK(m.Source("Logo Source 2") != nullptr);
    CHECK(m.Source("Fan Art Source 2") != nullptr);
    CHECK(Named<MixImage>(*m.mixData, "Marquee Mix 2") != nullptr);
    std::size_t configs = 0;
    for (const auto& child : m.fixture.gameConfig->Children())
        configs += dynamic_cast<ScraperGameMixConfig*>(child.get()) != nullptr ? 1 : 0;
    CHECK(configs == 1);
    // The existing configuration still uses the first mix.
    CHECK(m.Config()->MixRef().id == Named<MixImage>(*m.mixData, "Marquee Mix")->Id());
}

TEST_CASE("A name that is taken gets a number, and a configuration that already has the tag is left alone")
{
    Marquee m("MarqueeTaken");
    ScraperGameMixConfig* existing = m.fixture.AddMixConfig("Banner", "marquee", nullptr);
    auto added = m.Add();
    REQUIRE(added.has_value());
    CHECK_FALSE(added->configAdded);
    REQUIRE(added->notes.size() == 1);
    CHECK(added->notes[0].find("already published by Banner") != std::string::npos);
    CHECK(existing->MixRef().id.IsNull());
    CHECK(m.Config() == nullptr);
    // The mix and its sources are there for the person to use.
    CHECK(Named<MixImage>(*m.mixData, "Marquee Mix") != nullptr);
}

TEST_CASE("With several game configurations the configuration goes into the first and the note says which")
{
    Marquee m("MarqueeSeveral");
    auto* second = GDRegistry::Instance().Create<ScraperGameConfig>(CreateMode::New).release();
    second->SetName("More Games");
    REQUIRE(m.fixture.systemConfig->AddChild(std::unique_ptr<GDItem>(second)).has_value());
    auto added = m.Add();
    REQUIRE(added.has_value());
    CHECK(added->configAdded);
    CHECK(added->gameConfigName == "Games");
    REQUIRE(added->notes.size() == 1);
    CHECK(added->notes[0].find("2 game configurations") != std::string::npos);
    CHECK(added->notes[0].find("first, Games") != std::string::npos);
    CHECK(second->Children().empty());
}
