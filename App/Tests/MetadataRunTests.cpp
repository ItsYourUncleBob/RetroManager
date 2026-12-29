// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/Metadata/MetadataApplier.h"
#include "Scraper/Metadata/MetadataProgress.h"
#include "Scraper/Metadata/MetadataReportText.h"
#include "Scraper/Metadata/MetadataRunTask.h"
#include "Scraper/Metadata/MetadataRunner.h"
#include "Scraper/Metadata/MetadataSnapshotBuilder.h"
#include "Scraper/Scrape/ScrapedNodes.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"
#include "Support/TestMetadataData.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

const char* NotFoundText = "Erreur : Jeu non trouv\xC3\xA9 !";

// The made-up project with the pieces of a metadata run around it.
struct MetaFixture
{
    explicit MetaFixture(const std::string& name) : f(name) {}
    ~MetaFixture() { LaunchBoxImageIndexStore::Clear(); }

    // The made-up LaunchBox dump with text, its index built and kept in the resolver.
    void UseTextLaunchBox()
    {
        const std::filesystem::path folder = LaunchBoxFiles::FolderOf(f.cacheRoot);
        TestMetadataData::WriteLaunchBox(folder);
        LaunchBoxImageIndexStore::Clear();
        auto index = LaunchBoxImageIndexStore::Get(folder, LaunchBoxImageIndexStore::IndexFileOf(folder), nullptr, nullptr);
        REQUIRE(index.has_value());
        f.launchBox = std::make_unique<LaunchBoxResolver>(index->index, f.config->RegionPriority());
    }

    MetadataRunInputs Inputs()
    {
        MetadataRunInputs inputs;
        inputs.screenScraper.screenScraper = f.screenScraper.get();
        inputs.screenScraper.throttle = &f.throttle;
        inputs.screenScraper.screenScraperMaxThreads = 4;
        inputs.screenScraper.screenScraperCache = f.shards.get();
        inputs.screenScraper.cacheRoot = f.cacheRoot;
        inputs.launchBox = f.launchBox.get();
        return inputs;
    }
    MetadataSnapshot Snapshot(const ScrapeScopeRequest& request = {})
    {
        auto snapshot = MetadataSnapshotBuilder::Build(f.project.Document(), request, f.table);
        REQUIRE_MESSAGE(snapshot.has_value(), std::string(snapshot ? "" : snapshot.error().Message()));
        return std::move(*snapshot);
    }
    MetadataRunResult Run(const MetadataSnapshot& snapshot, int workers = 1, const std::atomic<bool>* cancel = nullptr, MetadataRunSink* sink = nullptr)
    {
        MetadataRunOptions options;
        options.workerThreads = workers;
        options.engine = TestScrapeFixture::Options(workers);
        MetadataRunner runner(Inputs(), options);
        auto run = runner.Run(snapshot, cancel != nullptr ? *cancel : f.neverCancel, sink);
        REQUIRE_MESSAGE(run.has_value(), std::string(run ? "" : run.error().Message()));
        return std::move(*run);
    }
    MetadataReport Apply(const MetadataRunResult& run)
    {
        auto report = MetadataApplier::Apply(f.project.Document(), f.project.Stack(), run);
        REQUIRE_MESSAGE(report.has_value(), std::string(report ? "" : report.error().Message()));
        return std::move(*report);
    }
    static void SetOrigin(RetroGame& game, const std::string& field, MetadataOrigin origin) { game.MetadataOriginsMutable().emplace_back(field, origin); }
    static std::optional<MetadataOrigin> OriginOf(const RetroGame& game, const std::string& field)
    {
        for (const auto& [name, origin] : game.MetadataOrigins())
            if (name == field)
                return origin;
        return std::nullopt;
    }
    static const MetadataGameResult* Game(const MetadataRunResult& run, const std::string& name)
    {
        for (const MetadataGameResult& game : run.games)
            if (game.gameName == name)
                return &game;
        return nullptr;
    }
    std::filesystem::path RawFile(const std::string& gameId) const { return f.cacheRoot / "ScreenScraperCache" / "Raw" / "snes" / (gameId + ".json"); }

    TestScrapeFixture f;
};

// Two games, each with its own made-up answer.
void RouteAlphaBravo(MetaFixture& m)
{
    m.f.http.Route("romnom=Alpha.sfc", TestScrapeHttp::Answer(200, TestMetadataData::FullAnswer("101", "Alpha Title")));
    m.f.http.Route("romnom=Bravo.sfc", TestScrapeHttp::Answer(200, TestMetadataData::FullAnswer("102", "Bravo Title")));
}

} // namespace

TEST_CASE("A game with no stored answer is asked once; the answer is stored and the next run reads it from disk")
{
    MetaFixture m("MetaAskOnce");
    m.f.AddGame("Alpha");
    m.f.AddGame("Bravo");
    m.f.NoLaunchBox();
    m.f.UseScreenScraper();
    RouteAlphaBravo(m);
    const MetadataSnapshot snapshot = m.Snapshot();
    REQUIRE(snapshot.GameCount() == 2);

    const MetadataRunResult first = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 2);
    CHECK(first.counts.requests == 2);
    CHECK(first.counts.found == 2);
    CHECK(first.counts.storedAnswersRead == 0);
    const MetadataGameResult* alpha = MetaFixture::Game(first, "Alpha");
    REQUIRE(alpha != nullptr);
    CHECK(alpha->outcome == MetadataGameOutcome::Found);
    CHECK(alpha->askedScreenScraper);
    CHECK(alpha->merged.text.developer.value() == "Example Works");
    CHECK(alpha->merged.text.name.value() == "Alpha Title");
    CHECK(alpha->merged.Source(MetadataField::Developer) == MetadataSourceKind::ScreenScraper);
    // The raw answer is on disk, scrubbed.
    CHECK(std::filesystem::is_regular_file(m.RawFile("101")));
    const auto stored = ScreenScraperRawStore::Load(m.f.cacheRoot, "snes", "101");
    REQUIRE(stored.has_value());
    REQUIRE(stored->has_value());
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(**stored));

    // A new run, even with the stores read again from disk: no second request.
    m.f.shards = std::make_unique<ScreenScraperCacheStore>(m.f.cacheRoot);
    const MetadataRunResult second = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 2);
    CHECK(second.counts.requests == 0);
    CHECK(second.counts.storedAnswersRead == 2);
    CHECK(second.counts.found == 2);
    REQUIRE(MetaFixture::Game(second, "Bravo") != nullptr);
    CHECK_FALSE(MetaFixture::Game(second, "Bravo")->askedScreenScraper);
    CHECK(MetaFixture::Game(second, "Bravo")->merged.text.description.value() == "A made-up game & more.\nSecond line");
}

TEST_CASE("A game that has its ScreenScraper id reads the answer stored under it and asks nothing")
{
    MetaFixture m("MetaById");
    RetroGame* game = m.f.AddGame("Alpha");
    game->SetScreenScraperId(101);
    m.f.NoLaunchBox();
    m.f.UseScreenScraper();
    REQUIRE(ScreenScraperRawStore::Save(m.f.cacheRoot, "snes", "101", TestMetadataData::FullAnswer("101", "Alpha Title")).has_value());
    const MetadataRunResult run = m.Run(m.Snapshot());
    CHECK(m.f.http.Total() == 0);
    CHECK(run.counts.storedAnswersRead == 1);
    REQUIRE(MetaFixture::Game(run, "Alpha") != nullptr);
    CHECK(MetaFixture::Game(run, "Alpha")->merged.text.publisher.value() == "Fictional Games");
}

TEST_CASE("Without ScreenScraper set up the stored answers are still read and nothing is asked")
{
    MetaFixture m("MetaOffline");
    RetroGame* game = m.f.AddGame("Alpha");
    game->SetScreenScraperId(101);
    m.f.AddGame("Bravo");
    m.f.NoLaunchBox();
    m.f.NoScreenScraper();
    REQUIRE(ScreenScraperRawStore::Save(m.f.cacheRoot, "snes", "101", TestMetadataData::FullAnswer("101", "Alpha Title")).has_value());
    const MetadataRunResult run = m.Run(m.Snapshot());
    CHECK(m.f.http.Total() == 0);
    CHECK(MetaFixture::Game(run, "Alpha")->outcome == MetadataGameOutcome::Found);
    CHECK(MetaFixture::Game(run, "Bravo")->outcome == MetadataGameOutcome::NotFound);
    CHECK(run.counts.found == 1);
    CHECK(run.counts.notFound == 1);
}

TEST_CASE("A game ScreenScraper does not know is remembered and not asked about again")
{
    MetaFixture m("MetaNotFound");
    m.f.AddGame("Alpha");
    m.f.NoLaunchBox();
    m.f.UseScreenScraper();
    m.f.http.Route("jeuInfos.php", TestScrapeHttp::Answer(404, NotFoundText));
    const MetadataSnapshot snapshot = m.Snapshot();
    const MetadataRunResult first = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 1);
    CHECK(first.counts.notFound == 1);
    CHECK(first.games[0].outcome == MetadataGameOutcome::NotFound);
    CHECK(first.games[0].failure.empty());
    CHECK(first.counts.failed == 0);

    m.f.shards = std::make_unique<ScreenScraperCacheStore>(m.f.cacheRoot);
    const MetadataRunResult second = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 1);
    CHECK(second.counts.notFound == 1);
    CHECK(second.counts.screenScraperNotFound == 1);
}

TEST_CASE("An answer kept by the cache fill without its stored text is asked for once more")
{
    MetaFixture m("MetaShardOnly");
    m.f.AddGame("Alpha");
    m.f.NoLaunchBox();
    m.f.UseScreenScraper();
    m.f.http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestMetadataData::FullAnswer("101", "Alpha Title")));
    {
        auto shard = m.f.shards->Shard("snes");
        REQUIRE(shard.has_value());
        (*shard)->ReplaceEntry(TestScrapeFixture::ShardEntryWithBox("Alpha", "101", "4"));
        REQUIRE((*shard)->Save().has_value());
    }
    const MetadataSnapshot snapshot = m.Snapshot();
    const MetadataRunResult first = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 1);
    CHECK(first.games[0].outcome == MetadataGameOutcome::Found);
    CHECK(std::filesystem::is_regular_file(m.RawFile("101")));
    // And only once.
    const MetadataRunResult second = m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 1);
    CHECK(second.games[0].outcome == MetadataGameOutcome::Found);
}

TEST_CASE("A ScreenScraper failure is reported for the game with a safe text, never remembered, and LaunchBox fills in")
{
    MetaFixture m("MetaFailure");
    m.f.AddGame("Mystic Quest");
    m.f.UseScreenScraper();
    m.UseTextLaunchBox();
    m.f.http.Route("jeuInfos.php",
                   TestScrapeHttp::Answer(500, std::string("Erreur serveur for ") + TestScreenScraperAnswers::UserName + " " + TestScreenScraperAnswers::UserPassword));
    const MetadataSnapshot snapshot = m.Snapshot();
    const MetadataRunResult first = m.Run(snapshot);
    // Three attempts, then the failure; the game still got LaunchBox's text.
    CHECK(m.f.http.Count("jeuInfos.php") == 3);
    CHECK(first.counts.failed == 1);
    const MetadataGameResult& game = first.games[0];
    CHECK(game.outcome == MetadataGameOutcome::Found);
    CHECK_FALSE(game.failure.empty());
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(game.failure));
    CHECK(game.merged.Source(MetadataField::Developer) == MetadataSourceKind::LaunchBox);

    const MetadataReport report = m.Apply(first);
    const std::string text = MetadataReportText::Format(report);
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(text));
    CHECK(report.failedGames == 1);
    REQUIRE(report.failures.size() == 1);
    CHECK(report.failures[0].second == 1);

    // Not cached: the next run asks again.
    (void)m.Run(snapshot);
    CHECK(m.f.http.Count("jeuInfos.php") == 6);
}

TEST_CASE("LaunchBox text fills a game that ScreenScraper does not have; the origin says which source")
{
    MetaFixture m("MetaLaunchBox");
    RetroGame* mystic = m.f.AddGame("Mystic Quest");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    const MetadataRunResult run = m.Run(m.Snapshot());
    CHECK(run.counts.found == 1);
    const MetadataReport report = m.Apply(run);
    CHECK(report.changed);
    CHECK(report.gamesChanged == 1);
    CHECK(mystic->Description() == "A made-up quest.\nSecond line & more");
    CHECK(mystic->Rating() == doctest::Approx(0.8f));
    CHECK(mystic->ReleaseDate() == "19940305T000000");
    CHECK(mystic->Developer() == "Example Works");
    CHECK(mystic->Publisher() == "Fictional Games");
    CHECK(mystic->Genre() == "Action, Adventure");
    CHECK(mystic->Players() == "2");
    // Fields LaunchBox has nothing for stay as they are; the name is not touched.
    CHECK(mystic->Family().empty());
    CHECK(mystic->Name() == "Mystic Quest");
    CHECK(MetaFixture::OriginOf(*mystic, "Description") == MetadataOrigin::ScrapedLaunchBox);
    CHECK(MetaFixture::OriginOf(*mystic, "Rating") == MetadataOrigin::ScrapedLaunchBox);
    CHECK_FALSE(MetaFixture::OriginOf(*mystic, "Family").has_value());
    CHECK_FALSE(MetaFixture::OriginOf(*mystic, "Name").has_value());
    CHECK(report.fieldsFilled == 7);
    CHECK(report.perSource[1] == 7);
    CHECK(report.perSource[0] == 0);
    CHECK(report.perField[MetadataFields::Index(MetadataField::Developer)] == 1);
}

TEST_CASE("Source choices: ScreenScraper first fills the gaps from LaunchBox; Only never asks the other; LaunchBox first skips the request it does not need")
{
    MetaFixture m("MetaChoices");
    RetroGame* mystic = m.f.AddGame("Mystic Quest");
    m.f.UseScreenScraper();
    m.UseTextLaunchBox();
    // ScreenScraper has the developer, the family and the name of the game, nothing else.
    m.f.http.Route("jeuInfos.php",
                   TestScrapeHttp::Answer(200, TestMetadataData::Answer("500", R"("noms":[{"region":"us","text":"Mystic Quest SS"}],"developpeur":{"text":"SS Dev"},)"
                                                                               R"("familles":[{"noms":[{"langue":"en","text":"Mystic Series"}]}])")));

    SUBCASE("Any: ScreenScraper first, LaunchBox for the rest")
    {
        const MetadataRunResult run = m.Run(m.Snapshot());
        const MetadataGameResult& game = run.games[0];
        CHECK(game.merged.text.developer.value() == "SS Dev");
        CHECK(game.merged.Source(MetadataField::Developer) == MetadataSourceKind::ScreenScraper);
        CHECK(game.merged.text.family.value() == "Mystic Series");
        CHECK(game.merged.text.publisher.value() == "Fictional Games");
        CHECK(game.merged.Source(MetadataField::Publisher) == MetadataSourceKind::LaunchBox);
        const MetadataReport report = m.Apply(run);
        CHECK(mystic->Developer() == "SS Dev");
        CHECK(MetaFixture::OriginOf(*mystic, "Developer") == MetadataOrigin::ScrapedScreenScraper);
        CHECK(MetaFixture::OriginOf(*mystic, "Publisher") == MetadataOrigin::ScrapedLaunchBox);
        CHECK(mystic->Family() == "Mystic Series");
        CHECK(report.perSource[0] == 2);
        CHECK(report.perSource[1] == 6);
    }
    SUBCASE("LaunchBox first")
    {
        m.f.config->SetMetadataSource(ImageSource::LaunchBoxFirst);
        const MetadataRunResult run = m.Run(m.Snapshot());
        CHECK(run.games[0].merged.text.developer.value() == "Example Works");
        CHECK(run.games[0].merged.text.family.value() == "Mystic Series");
    }
    SUBCASE("ScreenScraper only never reads LaunchBox")
    {
        m.f.config->SetMetadataSource(ImageSource::ScreenScraperOnly);
        const MetadataRunResult run = m.Run(m.Snapshot());
        CHECK(run.games[0].merged.text.developer.value() == "SS Dev");
        CHECK_FALSE(run.games[0].merged.text.publisher.has_value());
    }
    SUBCASE("LaunchBox only never asks ScreenScraper")
    {
        m.f.config->SetMetadataSource(ImageSource::LaunchBoxOnly);
        const MetadataRunResult run = m.Run(m.Snapshot());
        CHECK(m.f.http.Count("jeuInfos.php") == 0);
        CHECK(run.games[0].merged.text.developer.value() == "Example Works");
        CHECK_FALSE(run.games[0].merged.text.family.has_value());
    }
    SUBCASE("LaunchBox first asks ScreenScraper only when a field the user does not own is still empty")
    {
        m.f.config->SetMetadataSource(ImageSource::LaunchBoxFirst);
        // LaunchBox has no family: with the family the user's, LaunchBox has everything that is left and ScreenScraper is not asked.
        MetaFixture::SetOrigin(*mystic, "Family", MetadataOrigin::User);
        const MetadataRunResult run = m.Run(m.Snapshot());
        CHECK(m.f.http.Count("jeuInfos.php") == 0);
        CHECK(run.games[0].outcome == MetadataGameOutcome::Found);
    }
    SUBCASE("A system configuration overrides the project's choice for the systems it covers")
    {
        m.f.config->SetMetadataSource(ImageSource::ScreenScraperOnly);
        m.f.systemConfig->SetMetadataSource(ImageSource::LaunchBoxOnly);
        const MetadataSnapshot snapshot = m.Snapshot();
        CHECK(snapshot.sourceOfSystem.at("snes") == ImageSource::LaunchBoxOnly);
        CHECK(m.Run(snapshot).games[0].merged.text.developer.value() == "Example Works");
        // A configuration for other systems does not apply; one that says Any leaves the project's choice.
        m.f.systemConfig->SpecificSystemsMutable() = {"nes"};
        CHECK(m.Snapshot().sourceOfSystem.at("snes") == ImageSource::ScreenScraperOnly);
        m.f.systemConfig->SpecificSystemsMutable().clear();
        m.f.systemConfig->SetMetadataSource(ImageSource::Any);
        CHECK(m.Snapshot().sourceOfSystem.at("snes") == ImageSource::ScreenScraperOnly);
    }
}

TEST_CASE("A field of origin User is never changed; every other origin is replaced; a game that is all the user's is not looked up")
{
    MetaFixture m("MetaUser");
    RetroGame* mystic = m.f.AddGame("Mystic Quest");
    RetroGame* zeta = m.f.AddGame("Zeta Quest");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    mystic->SetDescription("typed by the user");
    MetaFixture::SetOrigin(*mystic, "Description", MetadataOrigin::User);
    mystic->SetDeveloper("From the gamelist");
    MetaFixture::SetOrigin(*mystic, "Developer", MetadataOrigin::Source);
    mystic->SetPublisher("An old scrape");
    MetaFixture::SetOrigin(*mystic, "Publisher", MetadataOrigin::Scraped);
    mystic->SetGenre("Identified genre");
    MetaFixture::SetOrigin(*mystic, "Genre", MetadataOrigin::Identified);
    // No origin at all: the value is the source's.
    mystic->SetPlayers("1");
    // Everything of Zeta Quest is the user's.
    for (const MetadataField field : MetadataFields::All())
        MetaFixture::SetOrigin(*zeta, std::string(MetadataFields::PropertyName(field)), MetadataOrigin::User);
    zeta->SetDeveloper("Mine");

    const MetadataRunResult run = m.Run(m.Snapshot());
    CHECK(MetaFixture::Game(run, "Zeta Quest")->outcome == MetadataGameOutcome::AllUser);
    CHECK(run.counts.allUser == 1);
    const MetadataReport report = m.Apply(run);
    CHECK(report.gamesAllUser == 1);
    CHECK(mystic->Description() == "typed by the user");
    CHECK(MetaFixture::OriginOf(*mystic, "Description") == MetadataOrigin::User);
    CHECK(mystic->Developer() == "Example Works");
    CHECK(MetaFixture::OriginOf(*mystic, "Developer") == MetadataOrigin::ScrapedLaunchBox);
    CHECK(mystic->Publisher() == "Fictional Games");
    CHECK(mystic->Genre() == "Action, Adventure");
    CHECK(MetaFixture::OriginOf(*mystic, "Genre") == MetadataOrigin::ScrapedLaunchBox);
    CHECK(mystic->Players() == "2");
    // The origin entry was changed, not added twice.
    int developerEntries = 0;
    for (const auto& [name, origin] : mystic->MetadataOrigins())
        if (name == "Developer")
            ++developerEntries;
    CHECK(developerEntries == 1);
    CHECK(zeta->Developer() == "Mine");
    CHECK(zeta->ReleaseDate().empty());

    // A value that is already what the source says is left alone (its origin too).
    zeta->MetadataOriginsMutable().clear();
    zeta->SetDeveloper("Zeta Team");
    const MetadataReport again = m.Apply(m.Run(m.Snapshot()));
    CHECK(again.perField[MetadataFields::Index(MetadataField::Developer)] == 0);
    CHECK_FALSE(MetaFixture::OriginOf(*zeta, "Developer").has_value());
    CHECK(zeta->ReleaseDate() == "19960101T000000");
}

TEST_CASE("The name is scraped only when the setting is on and is never the user's; the cache name is fixed first")
{
    MetaFixture m("MetaNames");
    RetroGame* mystic = m.f.AddGame("Mystic Quest (USA) (Rev 1)");
    RetroGame* zeta = m.f.AddGame("Zeta Quest (Europe)");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    // LaunchBox finds a game by its name without the trailing groups; its own name for it is "Mystic Quest".

    SUBCASE("off (the default): the name stays")
    {
        m.Apply(m.Run(m.Snapshot()));
        CHECK(mystic->Name() == "Mystic Quest (USA) (Rev 1)");
        CHECK(zeta->Name() == "Zeta Quest (Europe)");
        CHECK_FALSE(MetaFixture::OriginOf(*mystic, "Name").has_value());
        CHECK(mystic->Developer() == "Example Works");
    }
    SUBCASE("on: the name is replaced, its origin recorded, the cache name kept for the cache")
    {
        m.f.config->SetScrapeGameNames(true);
        MetaFixture::SetOrigin(*zeta, "Name", MetadataOrigin::User);
        const MetadataRunResult run = m.Run(m.Snapshot());
        const std::size_t before = m.f.project.Stack().Count();
        const MetadataReport report = m.Apply(run);
        CHECK(m.f.project.Stack().Count() == before + 1);
        CHECK(mystic->Name() == "Mystic Quest");
        CHECK(MetaFixture::OriginOf(*mystic, "Name") == MetadataOrigin::ScrapedLaunchBox);
        CHECK(report.namesChanged == 1);
        // The user's name stays, the rest of that game is still scraped.
        CHECK(zeta->Name() == "Zeta Quest (Europe)");
        CHECK(zeta->Developer() == "Zeta Team");
        // The game's ScraperGame has the name the cache stores its records under.
        GenericData::GDItem& root = *m.f.project.Document().Root();
        ScrapedData* scrapedData = ScrapedNodes::ScrapedDataOf(root);
        REQUIRE(scrapedData != nullptr);
        ScraperSystem* scraperSystem = ScrapedNodes::FindScraperSystem(*scrapedData, *m.f.snes);
        REQUIRE(scraperSystem != nullptr);
        ScraperGame* scraperGame = ScrapedNodes::FindScraperGame(*scraperSystem, mystic->Id());
        REQUIRE(scraperGame != nullptr);
        CHECK(scraperGame->CacheName() == "Mystic Quest (USA) (Rev 1)");
        // One undo step brings back the name and everything else, and the scraped nodes.
        m.f.project.Stack().Undo();
        CHECK(mystic->Name() == "Mystic Quest (USA) (Rev 1)");
        CHECK(mystic->Developer().empty());
        CHECK(mystic->MetadataOrigins().empty());
        CHECK(ScrapedNodes::FindScraperSystem(*scrapedData, *m.f.snes) == nullptr);
    }
}

TEST_CASE("The whole apply is one undo step, undo restores values and origins, redo applies them again")
{
    MetaFixture m("MetaUndo");
    RetroGame* mystic = m.f.AddGame("Mystic Quest");
    RetroGame* zeta = m.f.AddGame("Zeta Quest");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    mystic->SetDeveloper("Old Dev");
    MetaFixture::SetOrigin(*mystic, "Developer", MetadataOrigin::Source);
    zeta->SetPublisher("Typed");
    MetaFixture::SetOrigin(*zeta, "Publisher", MetadataOrigin::User);

    const std::size_t before = m.f.project.Stack().Count();
    const MetadataReport report = m.Apply(m.Run(m.Snapshot()));
    REQUIRE(report.changed);
    CHECK(report.gamesChanged == 2);
    CHECK(m.f.project.Stack().Count() == before + 1);
    CHECK(m.f.project.Stack().UndoText().find("Scrape Metadata") != std::string::npos);
    CHECK(mystic->Developer() == "Example Works");
    CHECK(zeta->Developer() == "Zeta Team");

    m.f.project.Stack().Undo();
    CHECK(mystic->Developer() == "Old Dev");
    CHECK(MetaFixture::OriginOf(*mystic, "Developer") == MetadataOrigin::Source);
    CHECK(mystic->Description().empty());
    CHECK(mystic->Rating() == 0.0f);
    CHECK(mystic->MetadataOrigins().size() == 1);
    CHECK(zeta->Developer().empty());
    CHECK(zeta->Publisher() == "Typed");
    CHECK(zeta->MetadataOrigins().size() == 1);

    m.f.project.Stack().Redo();
    CHECK(mystic->Developer() == "Example Works");
    CHECK(MetaFixture::OriginOf(*mystic, "Developer") == MetadataOrigin::ScrapedLaunchBox);
    CHECK(zeta->Developer() == "Zeta Team");

    // Running it again changes nothing and makes no undo step.
    const std::size_t steps = m.f.project.Stack().Count();
    const MetadataReport second = m.Apply(m.Run(m.Snapshot()));
    CHECK_FALSE(second.changed);
    CHECK(second.gamesChanged == 0);
    CHECK(second.gamesUnchanged == 2);
    CHECK(m.f.project.Stack().Count() == steps);
}

TEST_CASE("A game that left the project before the result was applied is counted, not an error")
{
    MetaFixture m("MetaGone");
    m.f.AddGame("Mystic Quest");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    const MetadataRunResult run = m.Run(m.Snapshot());
    RetroGame* game = m.f.project.Game("snes", "Mystic Quest");
    REQUIRE(game != nullptr);
    auto removed = m.f.snes->RemoveChild(game);
    REQUIRE(removed != nullptr);
    const MetadataReport report = m.Apply(run);
    CHECK(report.gamesGone == 1);
    CHECK_FALSE(report.changed);
}

TEST_CASE("A cancelled run looks at nobody and applies nothing")
{
    MetaFixture m("MetaCancel");
    m.f.AddGame("Alpha");
    m.f.AddGame("Bravo");
    m.f.NoLaunchBox();
    m.f.UseScreenScraper();
    RouteAlphaBravo(m);
    std::atomic<bool> cancel{true};
    const MetadataRunResult run = m.Run(m.Snapshot(), 1, &cancel);
    CHECK(run.cancelled);
    CHECK(m.f.http.Total() == 0);
    CHECK(run.counts.done == 0);
    CHECK(run.counts.skipped == 2);
    const std::size_t before = m.f.project.Stack().Count();
    const MetadataReport report = m.Apply(run);
    CHECK(report.cancelled);
    CHECK_FALSE(report.changed);
    CHECK(m.f.project.Stack().Count() == before);
    CHECK(MetadataReportText::Format(report).find("cancelled") != std::string::npos);
}

TEST_CASE("The scope: included games of the project or a system, exactly the games asked for otherwise")
{
    MetaFixture m("MetaScope");
    RetroGame* in = m.f.AddGame("Mystic Quest");
    RetroGame* out = m.f.AddGame("Zeta Quest", nullptr, false);
    m.f.AddGame("Alpha", m.f.nes);
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();

    CHECK(m.Snapshot().GameCount() == 2);
    ScrapeScopeRequest system;
    system.scope = ScrapeScope::System;
    system.systemId = "snes";
    CHECK(m.Snapshot(system).GameCount() == 1);
    ScrapeScopeRequest games;
    games.scope = ScrapeScope::Games;
    games.gameIds = {in->Id(), out->Id()};
    const MetadataSnapshot snapshot = m.Snapshot(games);
    CHECK(snapshot.GameCount() == 2);
    CHECK(snapshot.states.size() == 2);
    ScrapeScopeRequest images;
    images.scope = ScrapeScope::SystemImages;
    CHECK_FALSE(MetadataSnapshotBuilder::Build(m.f.project.Document(), images, m.f.table).has_value());
}

TEST_CASE("The progress sink counts the games; the report text lists what was not found")
{
    MetaFixture m("MetaProgress");
    m.f.AddGame("Mystic Quest");
    m.f.AddGame("Nobody Made This");
    m.f.NoScreenScraper();
    m.UseTextLaunchBox();
    MetadataProgress progress;
    const MetadataRunResult run = m.Run(m.Snapshot(), 1, nullptr, &progress);
    const MetadataProgress::View view = progress.Get();
    CHECK(view.started);
    CHECK(view.counts.games == 2);
    CHECK(view.counts.done == 2);
    CHECK_FALSE(view.lastGame.empty());
    CHECK(run.counts.fieldsPlanned == 7);

    const MetadataReport report = m.Apply(run);
    REQUIRE(report.notFound.size() == 1);
    CHECK(report.notFound[0] == "snes: Nobody Made This");
    const std::string text = MetadataReportText::Format(report);
    CHECK(text.find("snes: Nobody Made This") != std::string::npos);
    CHECK(text.find("Developer: 1 (ScreenScraper 0, LaunchBox 1)") != std::string::npos);
    CHECK(MetadataReportText::Summary(report).find("1 games changed, 7 fields filled (ScreenScraper 0, LaunchBox 7); 1 games nothing was found for") != std::string::npos);
}

TEST_CASE("Several workers ask each game once")
{
    MetaFixture m("MetaWorkers");
    for (int i = 0; i < 12; ++i)
    {
        const std::string name = "Game" + std::to_string(i);
        m.f.AddGame(name);
        m.f.http.Route("romnom=" + name + ".sfc", TestScrapeHttp::Answer(200, TestMetadataData::FullAnswer(std::to_string(300 + i), name + " Title")));
    }
    m.f.NoLaunchBox();
    m.f.UseScreenScraper(4);
    const MetadataRunResult run = m.Run(m.Snapshot(), 4);
    CHECK(run.counts.found == 12);
    CHECK(m.f.http.Count("jeuInfos.php") == 12);
    CHECK(run.counts.requests == 12);
    const MetadataReport report = m.Apply(run);
    CHECK(report.gamesChanged == 12);
}

TEST_CASE("The task runs without ScreenScraper credentials on LaunchBox alone and puts the services' notes in front")
{
    MetaFixture m("MetaTask");
    m.f.AddGame("Mystic Quest");
    m.UseTextLaunchBox();
    ScrapeServices::Options options;
    options.developerCredentials = std::make_pair(std::string(), std::string());
    TestScrapeHttp http;
    ScreenScraperFakeClock clock;
    auto created = ScrapeServices::Create(m.f.project.Document(), m.f.table, http, nullptr, clock, nullptr, options);
    REQUIRE(created.has_value());
    std::shared_ptr<ScrapeServices> services(std::move(*created));
    auto snapshot = MetadataSnapshotBuilder::Build(m.f.project.Document(), {}, m.f.table, &services->CacheNames());
    REQUIRE(snapshot.has_value());
    auto progress = std::make_shared<MetadataProgress>();
    MetadataRunTask task(services, std::make_shared<const MetadataSnapshot>(std::move(*snapshot)), {}, progress, std::make_shared<std::atomic<bool>>(false));
    task.Run();
    REQUIRE(task.Result().has_value());
    const MetadataRunResult& run = *task.Result();
    bool noted = false;
    for (const std::string& note : run.notes)
        noted = noted || note.find("ScreenScraper is not used") != std::string::npos;
    CHECK(noted);
    CHECK(run.counts.found == 1);
    CHECK(progress->Get().screenScraperKnown);
    CHECK_FALSE(progress->Get().screenScraper.enabled);
    CHECK(http.Total() == 0);
}

TEST_CASE("Scrape Metadata of 5,000 games from stored answers [perf]")
{
    char* value = nullptr;
    std::size_t length = 0;
    const bool enabled = _dupenv_s(&value, &length, "RETRO_PERF") == 0 && value != nullptr;
    std::free(value);
    if (!enabled)
        return;
    MetaFixture m("MetaPerf");
    constexpr int Count = 5000;
    for (int i = 0; i < Count; ++i)
    {
        RetroGame* game = m.f.AddGame("Perf Game " + std::to_string(i));
        game->SetScreenScraperId(1000 + i);
        REQUIRE(ScreenScraperRawStore::Save(m.f.cacheRoot, "snes", std::to_string(1000 + i),
                                            TestMetadataData::FullAnswer(std::to_string(1000 + i), "Perf Title " + std::to_string(i)))
                    .has_value());
    }
    m.f.NoLaunchBox();
    m.f.NoScreenScraper();
    const auto t0 = std::chrono::steady_clock::now();
    const MetadataSnapshot snapshot = m.Snapshot();
    const auto t1 = std::chrono::steady_clock::now();
    const MetadataRunResult run = m.Run(snapshot);
    const auto t2 = std::chrono::steady_clock::now();
    const MetadataReport report = m.Apply(run);
    const auto t3 = std::chrono::steady_clock::now();
    const auto seconds = [](auto a, auto b) { return std::chrono::duration<double>(b - a).count(); };
    std::printf("  scrape metadata, 5,000 games from stored answers: snapshot %.3f s, run %.3f s (%zu answers read), apply %.3f s (%zu fields)\n", seconds(t0, t1),
                seconds(t1, t2), run.counts.storedAnswersRead, seconds(t2, t3), report.fieldsFilled);
    CHECK(run.counts.found == Count);
    CHECK(report.gamesChanged == Count);
}
