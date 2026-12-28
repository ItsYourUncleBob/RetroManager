// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "Imaging/MixCompositor.h"
#include "Imaging/MixGenerateRun.h"
#include "Imaging/MixGenerator.h"
#include "Imaging/MixPlanBuilder.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;

namespace
{

double Since(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

bool PerfEnabled()
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    return enabled;
}

} // namespace

TEST_CASE("mix plan and compose time, 2,000 games and a 1920 x 360 mix with three layers [perf]")
{
    if (!PerfEnabled())
        return;
    constexpr int Games = 2000;
    TestMixFixture fixture("MixPerf");
    auto* logoSource = fixture.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
    auto* fanartSource = fixture.AddSharedGameSource("Fanart Source", GameImageMediaType::FanartBackground);
    MixImage* mix = fixture.AddMix("Marquee Mix", 1920, 360);
    MixLayer* back = fixture.AddLayer(*mix, "Back", fanartSource);
    TestValues::SetEnum(*back->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*back->Transform(), "FitSize", 1920.0f, 360.0f);
    MixLayer* tint = fixture.AddLayer(*mix, "Tint");
    TestValues::SetEnum(*tint, "Kind", "SolidColor");
    TestValues::SetEnum(*tint->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*tint->Transform(), "FitSize", 1920.0f, 360.0f);
    TestValues::SetFloat(*tint->Display(), "Opacity", 0.4f);
    TestValues::SetFloat(*tint->Display(), "ZIndex", 1.0f);
    MixLayer* logo = fixture.AddLayer(*mix, "Logo", logoSource);
    TestValues::SetEnum(*logo->Transform(), "SizeMode", "FitWithin");
    TestValues::SetVector2(*logo->Transform(), "FitSize", 1600.0f, 300.0f);
    TestValues::SetVector2(*logo->Transform(), "Anchor", 0.5f, 0.5f);
    TestValues::SetVector2(*logo->Transform(), "Origin", 0.5f, 0.5f);
    TestValues::SetFloat(*logo->Display(), "ZIndex", 2.0f);
    fixture.AddMixConfig("Marquee", "marquee", mix);

    // One shared 1920 x 1080 fan art and one 800 x 300 logo for every game (a gradient-free plain picture compresses well: the decode is what counts).
    TestMixFixture::WritePng(fixture.cacheRoot / "snes" / "shared" / "fanart.png", 1920, 1080, Color{30, 60, 90, 255});
    TestMixFixture::WritePng(fixture.cacheRoot / "snes" / "shared" / "logo.png", 800, 300, Color{250, 200, 20, 255});
    std::vector<RetroGame*> games;
    for (int i = 0; i < Games; ++i)
    {
        RetroGame* game = fixture.AddGame("Perf Game " + std::to_string(i));
        fixture.GiveSharedGameImage(*game, *logoSource, GameImageMediaType::ClearLogo, "shared/logo.png");
        fixture.GiveSharedGameImage(*game, *fanartSource, GameImageMediaType::FanartBackground, "shared/fanart.png");
        games.push_back(game);
    }
    fixture.project.Save();

    MixPlanBuilder builder(fixture.Document());
    auto start = std::chrono::steady_clock::now();
    std::size_t complete = 0;
    for (RetroGame* game : games)
        complete += builder.Build(*mix, game).HasActiveLevel() ? 1 : 0;
    const double planSeconds = Since(start);
    CHECK(complete == static_cast<std::size_t>(Games));

    start = std::chrono::steady_clock::now();
    builder.Refresh();
    auto snapshot = MixGenerator::BuildSnapshot(builder, MixGenerateScope::Project(), MixGenerateMode::Stale);
    const double snapshotSeconds = Since(start);
    REQUIRE(snapshot.has_value());
    CHECK(snapshot->items.size() == static_cast<std::size_t>(Games));

    const MixPlan plan = builder.Build(*mix, games.front());
    constexpr int Repeats = 5;
    start = std::chrono::steady_clock::now();
    for (int i = 0; i < Repeats; ++i)
    {
        auto composed = MixCompositor::Compose(plan);
        REQUIRE(composed.has_value());
    }
    const double composeSeconds = Since(start) / Repeats;

    std::printf("  plan, %d games, 3 layers each: %.3f s (%.1f us a game)\n", Games, planSeconds, planSeconds / Games * 1e6);
    std::printf("  generate snapshot (outputs, plans, tags, files, index), %d games: %.3f s\n", Games, snapshotSeconds);
    std::printf("  compose 1920 x 360, 3 layers (1920 x 1080 fan art stretched, tint, 800 x 300 logo fitted; decode included): %.3f s\n", composeSeconds);
}
