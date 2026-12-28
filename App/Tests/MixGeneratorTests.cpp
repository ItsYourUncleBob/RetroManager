// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <fstream>

#include "GDImage.h"
#include "Imaging/MixGenerateRun.h"
#include "Imaging/MixGenerateTask.h"
#include "Imaging/MixGenerator.h"
#include "Imaging/MixIndex.h"
#include "Imaging/MixOutputs.h"
#include "Support/TestMixFixture.h"
#include "Support/TestPixels.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::Color;
using GenericData::GDImage;

namespace fs = std::filesystem;

namespace
{

constexpr Color Red{255, 0, 0, 255};
constexpr Color Green{0, 255, 0, 255};

// Two scraped games with a logo each and a marquee mix (the logo stretched over a 32 x 8 canvas) with the output tag "marquee".
struct Generating
{
    explicit Generating(const std::string& name) : fixture(name), builder(fixture.Document())
    {
        mystic = fixture.AddGame("Mystic Quest");
        zeta = fixture.AddGame("Zeta Quest");
        source = fixture.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        mix = fixture.AddMix("Marquee Mix", 32, 8);
        logo = fixture.AddLayer(*mix, "Logo", source);
        TestValues::SetEnum(*logo->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*logo->Transform(), "FitSize", 32.0f, 8.0f);
        config = fixture.AddMixConfig("Marquee", "marquee", mix);
        mysticLogo = fixture.GiveGameImage(*mystic, *source, GameImageMediaType::ClearLogo, 8, 4, Red);
        zetaLogo = fixture.GiveGameImage(*zeta, *source, GameImageMediaType::ClearLogo, 8, 4, Green);
        fixture.project.Save();
    }

    MixGenerateReport Run(MixGenerateMode mode, const MixGenerateScope& scope = MixGenerateScope::Project(), int workers = 2)
    {
        builder.Refresh();
        auto snapshot = MixGenerator::BuildSnapshot(builder, scope, mode);
        REQUIRE_MESSAGE(snapshot.has_value(), std::string(snapshot ? "" : snapshot.error().Message()));
        std::atomic<bool> cancel{false};
        return MixGenerateRun::Run(*snapshot, cancel, nullptr, workers);
    }

    [[nodiscard]] fs::path Output(const std::string& game) const { return fixture.ProjectFolder() / "Generated" / "snes" / "marquee" / (game + ".png"); }
    [[nodiscard]] fs::path IndexFile() const { return fixture.ProjectFolder() / "Generated" / "snes" / "MixIndex.json"; }

    TestMixFixture fixture;
    MixPlanBuilder builder;
    RetroGame* mystic = nullptr;
    RetroGame* zeta = nullptr;
    MixGameMediaSource* source = nullptr;
    MixImage* mix = nullptr;
    MixLayer* logo = nullptr;
    ScraperGameMixConfig* config = nullptr;
    fs::path mysticLogo;
    fs::path zetaLogo;
};

GDImage Decode(const fs::path& file)
{
    auto image = GDImage::DecodeFile(file);
    REQUIRE_MESSAGE(image.has_value(), file.generic_string());
    return **image;
}

void Rewrite(const fs::path& file, int width, int height, Color colour)
{
    // Another size, so that the identity of the file changes whatever the time resolution.
    TestMixFixture::WritePng(file, width, height, colour);
}

} // namespace

TEST_CASE("Names of the outputs: the rom stem, the folder and the file")
{
    CHECK(MixOutputs::RomStem("./Mystic Quest (USA).zip") == "Mystic Quest (USA)");
    CHECK(MixOutputs::RomStem("./sub/folder/game.v1.sfc") == "game.v1");
    CHECK(MixOutputs::RomStem("noext") == "noext");
    CHECK(MixOutputs::RomStem("./.hidden") == ".hidden");
    CHECK(MixOutputs::RomStem("").empty());
    CHECK(MixOutputs::IsUsableName("marquee"));
    CHECK_FALSE(MixOutputs::IsUsableName("a/b"));
    CHECK_FALSE(MixOutputs::IsUsableName("..\\x"));
    CHECK_FALSE(MixOutputs::IsUsableName(".."));
    CHECK(MixOutputs::Key("marquee", "Game") == "marquee/Game");
    CHECK(MixOutputs::OutputFile("D:/Example/project", "snes", "marquee", "Game").generic_string() == "D:/Example/project/Generated/snes/marquee/Game.png");
    CHECK(MixOutputs::IndexFile("D:/Example/project", "snes").generic_string() == "D:/Example/project/Generated/snes/MixIndex.json");
}

TEST_CASE("The index round trips, and a missing or damaged file is an empty index")
{
    TestFolder folder("MixIndexFile");
    const fs::path file = folder.Path() / "Generated" / "snes" / "MixIndex.json";
    std::string problem;
    CHECK(MixIndex::Load(file, &problem).Size() == 0);
    CHECK(problem.empty());

    MixIndex index;
    index.Set("marquee/Game One", "aaaa");
    index.Set("marquee/Game Two", "bbbb");
    index.Set("other/Game One", "cccc");
    index.Erase("marquee/Game Two");
    REQUIRE(index.Save(file).has_value());
    CHECK_FALSE(index.Changed());
    CHECK_FALSE(fs::exists(fs::path(file.string() + ".tmp")));

    MixIndex loaded = MixIndex::Load(file, &problem);
    CHECK(problem.empty());
    CHECK(loaded.Size() == 2);
    CHECK(loaded.Tag("marquee/Game One") == "aaaa");
    CHECK(loaded.Tag("marquee/Game Two").empty());

    for (const char* damaged : {"", "{not json", "[1,2,3]", "{\"Version\":1}", "{\"Version\":1,\"Tags\":[1]}"})
    {
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << damaged;
        }
        std::string why;
        MixIndex empty = MixIndex::Load(file, &why);
        CHECK(empty.Size() == 0);
        CHECK_FALSE(why.empty());
    }
}

TEST_CASE("Stale mode generates what is missing or changed, and only that")
{
    Generating g("MixGenStale");
    MixGenerateReport first = g.Run(MixGenerateMode::Stale);
    CHECK(first.generated.size() == 2);
    CHECK(first.upToDate == 0);
    CHECK(first.failed.empty());
    CHECK(first.cannotBuild.empty());
    REQUIRE(fs::is_regular_file(g.Output("Mystic Quest")));
    REQUIRE(fs::is_regular_file(g.Output("Zeta Quest")));
    REQUIRE(fs::is_regular_file(g.IndexFile()));
    CHECK_FALSE(fs::exists(g.fixture.ProjectFolder() / "Generated" / "snes" / "marquee" / "Mystic Quest.png.tmp"));
    const GDImage mystic = Decode(g.Output("Mystic Quest"));
    REQUIRE(mystic.width == 32);
    REQUIRE(mystic.height == 8);
    CHECK(TestPixels::Same(TestPixels::At(mystic, 0, 0), Red));
    CHECK(TestPixels::Same(TestPixels::At(mystic, 31, 7), Red));
    CHECK(TestPixels::Same(TestPixels::At(Decode(g.Output("Zeta Quest")), 5, 5), Green));
    CHECK(first.Text().find("Generated 2 pictures") != std::string::npos);

    SUBCASE("a second run does nothing")
    {
        const MixGenerateReport second = g.Run(MixGenerateMode::Stale);
        CHECK(second.generated.empty());
        CHECK(second.upToDate == 2);
    }
    SUBCASE("a changed source regenerates that game only")
    {
        Rewrite(g.mysticLogo, 10, 10, Color{0, 0, 255, 255});
        const MixGenerateReport second = g.Run(MixGenerateMode::Stale);
        REQUIRE(second.generated.size() == 1);
        CHECK(second.generated[0].gameName == "Mystic Quest");
        CHECK(second.upToDate == 1);
        CHECK(TestPixels::Same(TestPixels::At(Decode(g.Output("Mystic Quest")), 3, 3), Color{0, 0, 255, 255}));
    }
    SUBCASE("a changed mix regenerates every game")
    {
        TestValues::SetFloat(*g.logo->Display(), "Opacity", 0.5f);
        const MixGenerateReport second = g.Run(MixGenerateMode::Stale);
        CHECK(second.generated.size() == 2);
        CHECK(TestPixels::At(Decode(g.Output("Mystic Quest")), 3, 3).a == 128);
    }
    SUBCASE("a deleted picture is made again")
    {
        fs::remove(g.Output("Zeta Quest"));
        const MixGenerateReport second = g.Run(MixGenerateMode::Stale);
        REQUIRE(second.generated.size() == 1);
        CHECK(second.generated[0].gameName == "Zeta Quest");
    }
    SUBCASE("a damaged index makes everything stale and is rewritten")
    {
        {
            std::ofstream out(g.IndexFile(), std::ios::binary | std::ios::trunc);
            out << "{broken";
        }
        const MixGenerateReport second = g.Run(MixGenerateMode::Stale);
        CHECK(second.generated.size() == 2);
        CHECK_FALSE(second.notes.empty());
        const MixGenerateReport third = g.Run(MixGenerateMode::Stale);
        CHECK(third.generated.empty());
        CHECK(third.upToDate == 2);
    }
}

TEST_CASE("Missing mode only fills in what is not there; All regenerates everything")
{
    Generating g("MixGenModes");
    REQUIRE(g.Run(MixGenerateMode::Stale).generated.size() == 2);
    Rewrite(g.mysticLogo, 10, 10, Color{0, 0, 255, 255});
    fs::remove(g.Output("Zeta Quest"));
    const MixGenerateReport missing = g.Run(MixGenerateMode::Missing);
    REQUIRE(missing.generated.size() == 1);
    CHECK(missing.generated[0].gameName == "Zeta Quest");
    CHECK(missing.upToDate == 1);
    // The stale picture of Mystic Quest was left alone by Missing mode.
    CHECK(TestPixels::Same(TestPixels::At(Decode(g.Output("Mystic Quest")), 3, 3), Red));
    const MixGenerateReport all = g.Run(MixGenerateMode::All);
    CHECK(all.generated.size() == 2);
    CHECK(TestPixels::Same(TestPixels::At(Decode(g.Output("Mystic Quest")), 3, 3), Color{0, 0, 255, 255}));
}

TEST_CASE("A scope limits a run to some systems or games")
{
    Generating g("MixGenScope");
    RetroGame* nesGame = g.fixture.AddGame("Demo Puzzle", g.fixture.nes);
    g.fixture.GiveGameImage(*nesGame, *g.source, GameImageMediaType::ClearLogo, 8, 4, Red);
    SUBCASE("one game")
    {
        const MixGenerateReport report = g.Run(MixGenerateMode::Stale, MixGenerateScope::Games({g.zeta->Id()}));
        REQUIRE(report.generated.size() == 1);
        CHECK(report.generated[0].gameName == "Zeta Quest");
    }
    SUBCASE("one system")
    {
        const MixGenerateReport report = g.Run(MixGenerateMode::Stale, MixGenerateScope::Systems({g.fixture.nes->Id()}));
        REQUIRE(report.generated.size() == 1);
        CHECK(report.generated[0].gameName == "Demo Puzzle");
        CHECK(fs::is_regular_file(g.fixture.ProjectFolder() / "Generated" / "nes" / "marquee" / "Demo Puzzle.png"));
        CHECK_FALSE(fs::exists(g.Output("Mystic Quest")));
    }
    SUBCASE("the whole project")
    {
        CHECK(g.Run(MixGenerateMode::Stale).generated.size() == 3);
    }
}

TEST_CASE("When no layout is complete the old picture is removed and the report says why")
{
    Generating g("MixGenRemove");
    REQUIRE(g.Run(MixGenerateMode::Stale).generated.size() == 2);
    fs::remove(g.zetaLogo);
    const MixGenerateReport report = g.Run(MixGenerateMode::Stale);
    CHECK(report.generated.empty());
    REQUIRE(report.removed.size() == 1);
    CHECK(report.removed[0].gameName == "Zeta Quest");
    CHECK(report.removed[0].text.find("Logo Source") != std::string::npos);
    CHECK_FALSE(fs::exists(g.Output("Zeta Quest")));
    CHECK(fs::exists(g.Output("Mystic Quest")));
    CHECK(report.Text().find("1 removed") != std::string::npos);
    CHECK(MixIndex::Load(g.IndexFile()).Tag("marquee/Zeta Quest").empty());
    CHECK_FALSE(MixIndex::Load(g.IndexFile()).Tag("marquee/Mystic Quest").empty());

    // A run again: nothing left to remove, so the game is only listed as one that cannot be built.
    const MixGenerateReport again = g.Run(MixGenerateMode::Stale);
    CHECK(again.removed.empty());
    REQUIRE(again.cannotBuild.size() == 1);
    CHECK(again.cannotBuild[0].text.find("Logo Source") != std::string::npos);
}

TEST_CASE("A picture that cannot be decoded is a failure and the old picture goes")
{
    Generating g("MixGenBroken");
    REQUIRE(g.Run(MixGenerateMode::Stale).generated.size() == 2);
    {
        std::ofstream out(g.mysticLogo, std::ios::binary | std::ios::trunc);
        out << "not a picture at all";
    }
    const MixGenerateReport report = g.Run(MixGenerateMode::Stale);
    REQUIRE(report.failed.size() == 1);
    CHECK(report.failed[0].gameName == "Mystic Quest");
    CHECK(report.failed[0].text.find("Logo") != std::string::npos);
    CHECK_FALSE(fs::exists(g.Output("Mystic Quest")));
    CHECK(report.generated.empty());
}

TEST_CASE("A folder that cannot be written is a failure in the report")
{
    Generating g("MixGenUnwritable");
    {
        // A file where the Generated folder should be.
        std::ofstream out(g.fixture.ProjectFolder() / "Generated", std::ios::binary);
        out << "in the way";
    }
    const MixGenerateReport report = g.Run(MixGenerateMode::Stale);
    CHECK(report.generated.empty());
    CHECK(report.failed.size() == 2);
    CHECK_FALSE(report.failed.empty());
}

TEST_CASE("Cancelling stops the run and counts what was not looked at")
{
    Generating g("MixGenCancel");
    g.builder.Refresh();
    auto snapshot = MixGenerator::BuildSnapshot(g.builder, MixGenerateScope::Project(), MixGenerateMode::Stale);
    REQUIRE(snapshot.has_value());
    std::atomic<bool> cancel{true};
    MixGenerateProgress progress;
    const MixGenerateReport report = MixGenerateRun::Run(*snapshot, cancel, &progress, 2);
    CHECK(report.cancelled);
    CHECK(report.notProcessed == 2);
    CHECK(report.generated.empty());
    CHECK(progress.total == 2);
    CHECK_FALSE(fs::exists(g.Output("Mystic Quest")));
}

TEST_CASE("A task runs the same work for the job of a later step")
{
    Generating g("MixGenTask");
    g.builder.Refresh();
    auto snapshot = MixGenerator::BuildSnapshot(g.builder, MixGenerateScope::Project(), MixGenerateMode::Stale);
    REQUIRE(snapshot.has_value());
    auto shared = std::make_shared<const MixGenerateSnapshot>(std::move(*snapshot));
    auto progress = std::make_shared<MixGenerateProgress>();
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    MixGenerateTask task(shared, progress, cancel, 1);
    task.Run();
    CHECK(task.Report().generated.size() == 2);
    CHECK(progress->done == 2);
    CHECK(progress->generated == 2);
}

TEST_CASE("An output that cannot exist is listed as one that cannot be built")
{
    Generating g("MixGenCannot");
    g.fixture.AddMixConfig("Bad tag", "bad/tag", g.mix);
    g.fixture.AddMixConfig("Feeds another mix", "", g.mix);
    g.fixture.AddMixConfig("Same file", "marquee", g.mix);
    g.mystic->SetRomPath("");
    const MixGenerateReport report = g.Run(MixGenerateMode::Stale);
    // Mystic Quest: the ROM path is empty for every config; Zeta Quest: the good config, the bad tag and the duplicate.
    CHECK(report.generated.size() == 1);
    CHECK(report.generated[0].gameName == "Zeta Quest");
    std::string text;
    for (const MixGenerateEntry& entry : report.cannotBuild)
        text += entry.gameName + ": " + entry.text + "\n";
    CHECK(text.find("cannot be a folder name") != std::string::npos);
    CHECK(text.find("no ROM path") != std::string::npos);
    CHECK(text.find("the same picture file") != std::string::npos);
    // An empty tag is not an output at all.
    CHECK(text.find("is empty") == std::string::npos);
}

TEST_CASE("Generating does not change the project: not dirty, no undo step, nothing written to the tree")
{
    Generating g("MixGenProject");
    const std::string before = g.fixture.project.SaveSnapshot("before").string();
    REQUIRE_FALSE(g.fixture.Document().IsDirty());
    REQUIRE_FALSE(g.fixture.project.Stack().CanUndo());
    CHECK(g.Run(MixGenerateMode::All).generated.size() == 2);
    CHECK(g.Run(MixGenerateMode::Stale).upToDate == 2);
    CHECK_FALSE(g.fixture.Document().IsDirty());
    CHECK_FALSE(g.fixture.project.Stack().CanUndo());
    // The hidden property stays unused.
    CHECK(g.fixture.ScrapedOf(*g.mystic)->ProcessedImageTags().empty());
    GenericData::GDDocument copy("Copy");
    CHECK(g.fixture.project.DifferenceFrom(before, copy).empty());
}

TEST_CASE("The status of a generated picture and a picture made now for a preview")
{
    Generating g("MixGenQuery");
    ScraperGame* scraped = g.fixture.ScrapedOf(*g.mystic);
    MixIndexCache cache;
    MixGeneratedStatus status = MixGenerator::Query(g.builder, *g.config, *scraped, &cache);
    CHECK(status.problem.empty());
    CHECK_FALSE(status.fileExists);
    CHECK(status.hasActiveLevel);
    CHECK_FALSE(status.current);
    CHECK(status.output.file == g.Output("Mystic Quest"));

    REQUIRE(g.Run(MixGenerateMode::Stale).generated.size() == 2);
    cache.Clear();
    status = MixGenerator::Query(g.builder, *g.config, *scraped, &cache);
    CHECK(status.fileExists);
    CHECK(status.current);
    CHECK(status.storedTag == status.tag);

    Rewrite(g.mysticLogo, 10, 10, Color{0, 0, 255, 255});
    status = MixGenerator::Query(g.builder, *g.config, *scraped, &cache);
    CHECK(status.fileExists);
    CHECK_FALSE(status.current);

    fs::remove(g.mysticLogo);
    status = MixGenerator::Query(g.builder, *g.config, *scraped);
    CHECK_FALSE(status.hasActiveLevel);
    CHECK(status.whyNoLevel.find("Logo Source") != std::string::npos);

    // Composing now: an Error that says what is missing, then a picture once the file is back.
    auto none = MixGenerator::ComposeNow(g.builder, *g.config, *scraped);
    REQUIRE_FALSE(none.has_value());
    CHECK(std::string(none.error().Message()).find("Logo Source") != std::string::npos);
    Rewrite(g.mysticLogo, 8, 4, Green);
    auto made = MixGenerator::ComposeNow(g.builder, *g.config, *scraped);
    REQUIRE(made.has_value());
    CHECK(TestPixels::Same(TestPixels::At(*made->image, 1, 1), Green));
    CHECK_FALSE(g.fixture.Document().IsDirty());
}

TEST_CASE("A project that was never saved cannot be generated for")
{
    TestMixFixture fixture("MixGenUnsaved");
    fixture.Document().SetPath({});
    MixPlanBuilder builder(fixture.Document());
    auto snapshot = MixGenerator::BuildSnapshot(builder, MixGenerateScope::Project(), MixGenerateMode::Stale);
    CHECK_FALSE(snapshot.has_value());
}
