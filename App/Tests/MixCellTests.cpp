// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>

#include "Imaging/MixCellBuilder.h"
#include "Imaging/MixGenerateRun.h"
#include "Imaging/MixGenerator.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;

namespace
{

constexpr Color Red{255, 0, 0, 255};

// A saved project: games "Mystic Quest" (has a logo) and "Zeta Quest" (has none), a marquee mix with the output tag "marquee" and one that feeds another mix.
struct Cells
{
    explicit Cells(const std::string& name) : fixture(name)
    {
        mystic = fixture.AddGame("Mystic Quest");
        zeta = fixture.AddGame("Zeta Quest");
        source = fixture.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        mix = fixture.AddMix("Marquee Mix", 32, 8);
        logo = fixture.AddLayer(*mix, "Logo", source);
        TestValues::SetEnum(*logo->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*logo->Transform(), "FitSize", 32.0f, 8.0f);
        config = fixture.AddMixConfig("Marquee", "marquee", mix);
        fixture.GiveGameImage(*mystic, *source, GameImageMediaType::ClearLogo, 8, 4, Red);
        fixture.project.Save();
    }

    std::vector<MixCell> Build(const RetroGame& game)
    {
        MixPlanBuilder builder(fixture.Document());
        MixIndexCache indexes;
        return MixCellBuilder::Build(builder, indexes, game);
    }

    MixGenerateReport Generate(MixGenerateMode mode = MixGenerateMode::All)
    {
        MixPlanBuilder builder(fixture.Document());
        auto snapshot = MixGenerator::BuildSnapshot(builder, MixGenerateScope::Project(), mode);
        REQUIRE(snapshot.has_value());
        std::atomic<bool> cancel{false};
        return MixGenerateRun::Run(*snapshot, cancel, nullptr, 2);
    }

    TestMixFixture fixture;
    RetroGame* mystic = nullptr;
    RetroGame* zeta = nullptr;
    MixGameMediaSource* source = nullptr;
    MixImage* mix = nullptr;
    MixLayer* logo = nullptr;
    ScraperGameMixConfig* config = nullptr;
};

} // namespace

TEST_CASE("A mix cell says what the output of a game is: not generated, generated, stale after a change")
{
    Cells c("MixCellStates");
    std::vector<MixCell> cells = c.Build(*c.mystic);
    REQUIRE(cells.size() == 1);
    CHECK(cells[0].configId == c.config->Id());
    CHECK(cells[0].mixId == c.mix->Id());
    CHECK(cells[0].Label() == "Marquee (mix: Marquee Mix)");
    CHECK(cells[0].state == MixCellState::NotGenerated);
    CHECK(cells[0].StateLine() == "Not generated - Marquee Mix");
    CHECK(cells[0].HasPicture());
    CHECK_FALSE(cells[0].fileCurrent);
    CHECK(cells[0].outputRelative == "Generated/snes/marquee/Mystic Quest.png");
    CHECK(cells[0].ToolTip().find("Output: Generated/snes/marquee/Mystic Quest.png") != std::string::npos);
    CHECK_FALSE(cells[0].tag.empty());

    const MixGenerateReport report = c.Generate();
    REQUIRE(report.generated.size() == 1);
    cells = c.Build(*c.mystic);
    REQUIRE(cells.size() == 1);
    CHECK(cells[0].state == MixCellState::Generated);
    CHECK(cells[0].StateLine() == "Generated - Marquee Mix");
    CHECK(cells[0].fileCurrent);

    // A property of the layout changes what the picture is: the file is stale.
    TestValues::SetVector2(*c.logo->Transform(), "Pos", 3.0f, 1.0f);
    cells = c.Build(*c.mystic);
    CHECK(cells[0].state == MixCellState::Stale);
    CHECK(cells[0].StateLine() == "Stale - Marquee Mix");
    CHECK_FALSE(cells[0].fileCurrent);
    CHECK(cells[0].HasPicture());
    // Generating again makes it current.
    (void)c.Generate(MixGenerateMode::Stale);
    CHECK(c.Build(*c.mystic)[0].state == MixCellState::Generated);
}

TEST_CASE("A game no layout can be made for gets a cell that cannot be built and says what is missing")
{
    Cells c("MixCellMissing");
    const std::vector<MixCell> cells = c.Build(*c.zeta);
    REQUIRE(cells.size() == 1);
    CHECK(cells[0].state == MixCellState::CannotBuild);
    CHECK_FALSE(cells[0].HasPicture());
    CHECK(cells[0].StateLine() == "Cannot be built: missing Logo");
    CHECK(cells[0].missingText == "Logo");
    CHECK(cells[0].ToolTip().find("Logo: Logo Source") != std::string::npos);
}

TEST_CASE("The level that applies is named, a fallback by its name")
{
    Cells c("MixCellFallback");
    MixImageFallback* plain = c.fixture.AddFallback(*c.mix, "Plain", 32, 8);
    MixLayer* fill = c.fixture.AddLayer(*plain, "Fill");
    TestValues::SetEnum(*fill, "Kind", "SolidColor");
    TestValues::SetEnum(*fill->Transform(), "SizeMode", "Stretch");
    TestValues::SetVector2(*fill->Transform(), "FitSize", 32.0f, 8.0f);
    const std::vector<MixCell> cells = c.Build(*c.zeta);
    REQUIRE(cells.size() == 1);
    CHECK(cells[0].state == MixCellState::NotGenerated);
    CHECK(cells[0].levelText == "fallback: Plain");
    CHECK(cells[0].StateLine() == "Not generated - fallback: Plain");
}

TEST_CASE("A configuration without an output tag is labelled as feeding another mix, and a game that was not scraped says so")
{
    Cells c("MixCellFeeds");
    c.fixture.AddMixConfig("Inner", "", c.mix);
    const std::vector<MixCell> cells = c.Build(*c.mystic);
    REQUIRE(cells.size() == 2);
    CHECK(cells[1].configName == "Inner");
    CHECK(cells[1].state == MixCellState::Feeds);
    CHECK(cells[1].StateLine() == "Feeds another mix - Marquee Mix");
    CHECK(cells[1].outputRelative.empty());
    CHECK(cells[1].ToolTip().find("feeds another mix") != std::string::npos);
    CHECK(cells[1].HasPicture());

    // A game with no scraped node: nothing is generated for it yet; the picture can still be previewed.
    RetroGame* bare = c.fixture.project.AddGame(c.fixture.snes, "Bare Quest", "./Bare Quest.sfc", true);
    const std::vector<MixCell> bareCells = c.Build(*bare);
    REQUIRE(bareCells.size() == 2);
    CHECK(bareCells[0].notScraped);
    CHECK(bareCells[0].ToolTip().find("has not been scraped") != std::string::npos);
}
