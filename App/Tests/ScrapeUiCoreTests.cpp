// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <memory>

#include "GDFakeLoginStore.h"
#include "Scraper/Scrape/ScrapeEnvironment.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/ScrapeRunTask.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/Scrape/ScreenScraperCacheFillTask.h"
#include "Scraper/ScreenScraper/ScreenScraperAccount.h"
#include "Scraper/ScreenScraper/ScreenScraperAccountTestTask.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace
{

ScrapeServices::Options FakeDeveloper()
{
    ScrapeServices::Options options;
    options.developerCredentials = std::make_pair(std::string(TestScreenScraperAnswers::DevId), std::string(TestScreenScraperAnswers::DevPassword));
    return options;
}

// A project with two games, a LaunchBox and a ScreenScraper slot, saved so that its cache folder is found.
struct ScrapeUiCoreFixture
{
    explicit ScrapeUiCoreFixture(const std::string& name) : fixture(name)
    {
        fixture.AddGame("Mystic Quest");
        fixture.AddGame("Zeta Quest");
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
        fixture.UseLaunchBox();
        fixture.RouteLaunchBoxImages();
        fixture.RouteScreenScraperAnswers();
        fixture.project.Save();
    }

    std::expected<std::unique_ptr<ScrapeServices>, Error> Create(GDLoginStore* logins, ScrapeServices::Options options = FakeDeveloper())
    {
        return ScrapeServices::Create(fixture.project.Document(), fixture.table, fixture.http, logins, fixture.clock, nullptr, options);
    }

    TestScrapeFixture fixture;
    std::atomic<bool> noCancel{false};
};

} // namespace

TEST_SUITE("ScrapeUiCore")
{
    TEST_CASE("ScrapeServices::Create makes no request; ConnectScreenScraper asks the account once and the login goes with it")
    {
        ScrapeUiCoreFixture f("UiCoreSplit");
        GDFakeLoginStore logins;
        REQUIRE(ScreenScraperAccount::Save(logins, {TestScreenScraperAnswers::UserName, TestScreenScraperAnswers::UserPassword}).has_value());
        auto created = f.Create(&logins);
        REQUIRE(created.has_value());
        std::shared_ptr<ScrapeServices> services(std::move(*created));
        CHECK(f.fixture.http.Total() == 0);
        CHECK_FALSE(services->ScreenScraperOn());
        CHECK(services->LaunchBoxOn());
        CHECK(services->CacheRoot() == f.fixture.cacheRoot.lexically_normal());

        services->ConnectScreenScraper();
        CHECK(f.fixture.http.Total() == 1);
        CHECK(f.fixture.http.Count("ssuserInfos.php") == 1);
        REQUIRE(services->ScreenScraperOn());
        CHECK(services->UserInfo().maxThreads == 4);
        bool sentLogin = false;
        for (const std::string& url : f.fixture.http.Urls())
            sentLogin = sentLogin || url.find(TestScreenScraperAnswers::UserName) != std::string::npos;
        CHECK(sentLogin);
    }

    TEST_CASE("without developer credentials ScreenScraper is off, with a note, and nothing is asked")
    {
        ScrapeUiCoreFixture f("UiCoreNoDev");
        ScrapeServices::Options options;
        options.developerCredentials = std::make_pair(std::string(), std::string());
        auto created = f.Create(nullptr, options);
        REQUIRE(created.has_value());
        (*created)->ConnectScreenScraper();
        CHECK_FALSE((*created)->ScreenScraperOn());
        CHECK(f.fixture.http.Total() == 0);
        bool noted = false;
        for (const std::string& note : (*created)->Notes())
            noted = noted || note.find("developer credentials") != std::string::npos;
        CHECK(noted);
        ScrapeEnvironment environment;
        environment.developerCredentials = options.developerCredentials;
        CHECK_FALSE(environment.DeveloperCredentialsAvailable());
        environment.developerCredentials = FakeDeveloper().developerCredentials;
        CHECK(environment.DeveloperCredentialsAvailable());
    }

    TEST_CASE("a refused account turns ScreenScraper off with the reason, still without a request on Create")
    {
        ScrapeUiCoreFixture f("UiCoreRefused");
        f.fixture.http.Route("ssuserInfos.php", TestScrapeHttp::Answer(401, "Erreur de login"));
        auto created = f.Create(nullptr);
        REQUIRE(created.has_value());
        CHECK(f.fixture.http.Total() == 0);
        (*created)->ConnectScreenScraper();
        CHECK_FALSE((*created)->ScreenScraperOn());
        CHECK_FALSE((*created)->Notes().empty());
    }

    TEST_CASE("the scrape task connects, runs the engine, fills the progress state and puts the notes in front")
    {
        ScrapeUiCoreFixture f("UiCoreRunTask");
        auto created = f.Create(nullptr);
        REQUIRE(created.has_value());
        std::shared_ptr<ScrapeServices> services(std::move(*created));
        auto snapshot = std::make_shared<const ScrapeSnapshot>(f.fixture.Snapshot());
        auto progress = std::make_shared<ScrapeProgressState>();
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        ScrapeRunTask task(services, snapshot, TestScrapeFixture::Options(2), progress, cancel);
        task.Run();
        REQUIRE(task.Result().has_value());
        const ScrapeRunResult& run = *task.Result();
        CHECK_FALSE(run.cancelled);
        CHECK(run.counts.slotsTotal == 4);
        CHECK(run.counts.slotsDone == 4);
        CHECK(run.counts.downloaded + run.counts.fromCache + run.counts.notFound + run.counts.failed == 4);
        CHECK(run.counts.downloaded > 0);
        const ScrapeProgressState::View view = progress->Get();
        CHECK(view.started);
        CHECK(view.slotsTotal == 4);
        CHECK(view.counts.slotsDone == 4);
        CHECK_FALSE(view.lastFinished.empty());
        CHECK(view.bytes > 0);
        CHECK(view.screenScraperKnown);
        CHECK(view.screenScraper.enabled);
        CHECK(ScrapeProgressText::ScrapeFraction(view) == doctest::Approx(1.0f));
        CHECK(ScrapeProgressText::Scrape(view).find("Images 4 of 4") == 0);
        CHECK(ScrapeProgressText::Scrape(view).find("ScreenScraper: ") != std::string::npos);
        // The run's own cache is what the applier reads afterwards.
        CHECK_FALSE(services->MediaCache().Records().empty());
    }

    TEST_CASE("the scrape task of a cancelled run returns what was done, marked cancelled")
    {
        ScrapeUiCoreFixture f("UiCoreRunCancel");
        auto created = f.Create(nullptr);
        REQUIRE(created.has_value());
        std::shared_ptr<ScrapeServices> services(std::move(*created));
        auto snapshot = std::make_shared<const ScrapeSnapshot>(f.fixture.Snapshot());
        auto cancel = std::make_shared<std::atomic<bool>>(true);
        ScrapeRunTask task(services, snapshot, TestScrapeFixture::Options(2), std::make_shared<ScrapeProgressState>(), cancel);
        task.Run();
        REQUIRE(task.Result().has_value());
        CHECK(task.Result()->cancelled);
        CHECK(task.Result()->counts.downloaded == 0);
    }

    TEST_CASE("the cache fill task asks ScreenScraper about the games and reports the progress")
    {
        ScrapeUiCoreFixture f("UiCoreFillTask");
        auto created = f.Create(nullptr);
        REQUIRE(created.has_value());
        std::shared_ptr<ScrapeServices> services(std::move(*created));
        ScrapeScopeRequest request;
        auto snapshot = ScrapeSnapshotBuilder::Build(f.fixture.project.Document(), request, f.fixture.table, ScrapeSnapshotBuilder::Purpose::CacheFill, &services->CacheNames());
        REQUIRE(snapshot.has_value());
        auto shared = std::make_shared<const ScrapeSnapshot>(std::move(*snapshot));
        auto progress = std::make_shared<ScrapeProgressState>();
        ScreenScraperCacheFillOptions options;
        options.engine = TestScrapeFixture::Options(2);
        ScreenScraperCacheFillTask task(services, shared, options, progress, std::make_shared<std::atomic<bool>>(false));
        task.Run();
        REQUIRE(task.Result().has_value());
        const ScreenScraperCacheFillResult& fill = *task.Result();
        CHECK(fill.counts.toFetch == 2);
        CHECK(fill.counts.done == 2);
        CHECK(fill.counts.found == 2);
        const ScrapeProgressState::View view = progress->Get();
        CHECK(view.isFill);
        CHECK(view.fill.done == 2);
        CHECK(ScrapeProgressText::FillFraction(view) == doctest::Approx(1.0f));
        CHECK(ScrapeProgressText::Fill(view).find("ScreenScraper cache: 2 of 2 games") == 0);
    }

    TEST_CASE("the cache fill task says why ScreenScraper could not be set up")
    {
        ScrapeUiCoreFixture f("UiCoreFillOff");
        ScrapeServices::Options options;
        options.developerCredentials = std::make_pair(std::string(), std::string());
        auto created = f.Create(nullptr, options);
        REQUIRE(created.has_value());
        std::shared_ptr<ScrapeServices> services(std::move(*created));
        auto snapshot = std::make_shared<const ScrapeSnapshot>();
        ScreenScraperCacheFillTask task(services, snapshot, {}, std::make_shared<ScrapeProgressState>(), std::make_shared<std::atomic<bool>>(false));
        task.Run();
        REQUIRE_FALSE(task.Result().has_value());
        CHECK(std::string(task.Result().error().Message()).find("developer credentials") != std::string::npos);
    }

    TEST_CASE("the account test task returns the limits, the reason a login is refused, and never the password")
    {
        TestScrapeHttp http;
        http.Route("ssuserInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::UserInfo()));
        auto shared = std::shared_ptr<GDHttpClient>(std::shared_ptr<void>(), &http);
        auto cancel = std::make_shared<std::atomic<bool>>(false);
        const GDLogin login{TestScreenScraperAnswers::UserName, TestScreenScraperAnswers::UserPassword};
        ScreenScraperAccountTestTask ok(shared, TestScreenScraperAnswers::DevId, TestScreenScraperAnswers::DevPassword, login, cancel);
        ok.Run();
        CHECK(ok.Succeeded());
        CHECK(ok.Info().maxThreads == 4);
        CHECK(ok.Info().requestsToday == 120);
        CHECK(ok.Failure().empty());

        http.Route("ssuserInfos.php", TestScrapeHttp::Answer(401, "Erreur de login : Vérifier vos identifiants développeur !"));
        ScreenScraperAccountTestTask refused(shared, TestScreenScraperAnswers::DevId, TestScreenScraperAnswers::DevPassword, login, cancel);
        refused.Run();
        CHECK_FALSE(refused.Succeeded());
        CHECK_FALSE(refused.Failure().empty());
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(refused.Failure()));

        ScreenScraperAccountTestTask noDeveloper(shared, "", "", login, cancel);
        const std::size_t before = http.Total();
        noDeveloper.Run();
        CHECK_FALSE(noDeveloper.Succeeded());
        CHECK(http.Total() == before);
        CHECK(noDeveloper.Failure().find("developer credentials") != std::string::npos);
    }

    TEST_CASE("the log text lists the failures after the headline, capped, with the notes and what was applied, and holds no URL")
    {
        ScrapeRunResult run;
        run.counts.slotsTotal = 260;
        run.counts.slotsDone = 260;
        run.counts.downloaded = 10;
        run.counts.bytesDownloaded = 2048;
        run.counts.failed = 250;
        run.seconds = 1.5;
        run.screenScraper.enabled = false;
        run.screenScraper.disabledReason = "the daily limit was reached";
        for (int i = 0; i < 260; ++i)
        {
            ScrapeSlotResult slot;
            slot.systemId = "snes";
            slot.gameName = "Game " + std::to_string(i);
            slot.slotName = "Box";
            slot.outcome = i < 10 ? ScrapeOutcome::Downloaded : ScrapeOutcome::Failed;
            slot.failure = "the server answered 500";
            run.slots.push_back(slot);
        }
        run.notes = {"LaunchBox is not used: its data has not been downloaded"};
        ScrapeApplyReport applied;
        applied.changed = true;
        applied.gameMediaCreated = 10;
        const std::string text = ScrapeLogText::Scrape("Scrape Project", run, &applied, "ScrapeReport.txt");
        CHECK(text.starts_with("Scrape Project: 260 of 260 image(s) done: 10 downloaded (2.0 KB)"));
        CHECK(text.find("ScreenScraper: off (the daily limit was reached)") != std::string::npos);
        std::size_t failedLines = 0;
        for (std::size_t at = text.find("\n  failed:"); at != std::string::npos; at = text.find("\n  failed:", at + 1))
            ++failedLines;
        CHECK(failedLines == ScrapeLogText::MaxLoggedFailures + 1);
        CHECK(text.find("failed: ... and 50 more") != std::string::npos);
        CHECK(text.find("failed: Game 10 [snes], Box: the server answered 500") != std::string::npos);
        CHECK(text.find("failed: Game 10 [snes]") < text.find("note: LaunchBox is not used"));
        CHECK(text.find("note: LaunchBox is not used") < text.find("applied: 10 image(s) added"));
        CHECK(text.find("report: ScrapeReport.txt") != std::string::npos);
        CHECK(text.find("http") == std::string::npos);
        CHECK(ScrapeLogText::ImageCount(run) == 10);
    }

    TEST_CASE("the progress text names the counts, the bytes and the ScreenScraper status")
    {
        ScrapeProgressState state;
        CHECK(ScrapeProgressText::Scrape(state.Get()) == "Starting");
        CHECK(ScrapeProgressText::ScrapeFraction(state.Get()) < 0.0f);
        state.OnStarted(10, 4);
        ScrapeCounts counts;
        counts.slotsTotal = 10;
        counts.slotsDone = 3;
        counts.downloaded = 1;
        counts.fromCache = 1;
        counts.seeded = 1;
        counts.notFound = 0;
        counts.failed = 0;
        ScrapeSlotResult result;
        result.gameName = "Example Quest";
        state.OnSlotFinished(result, counts);
        state.OnBytes(1536);
        ScrapeScreenScraperStatus status;
        status.enabled = true;
        status.dailyRemaining = 99880;
        state.OnScreenScraperStatus(status);
        const std::string text = ScrapeProgressText::Scrape(state.Get());
        CHECK(text == "Images 3 of 10 | last: Example Quest | 1 downloaded, 2 from cache, 0 not found, 0 failed | 1.5 KB | ScreenScraper: 99880 requests left today");
        status.enabled = false;
        status.disabledReason = "the login was refused";
        state.OnScreenScraperStatus(status);
        CHECK(ScrapeProgressText::Scrape(state.Get()).ends_with("ScreenScraper: off (the login was refused)"));
        state.OnNote("a note");
        CHECK(state.Get().notes.size() == 1);
    }
}