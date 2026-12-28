// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <thread>

#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/Scrape/ScrapeLogText.h"
#include "Scraper/Scrape/ScrapeProgressState.h"
#include "Scraper/Scrape/ScrapeProgressText.h"
#include "Scraper/Scrape/ScrapeReport.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr int Patience = 5000;

// A live source with fixed numbers.
class FakeLive : public ScreenScraperLiveSource
{
public:
    Numbers Live() const override { return numbers; }
    Numbers numbers;
};

ScreenScraperLiveSource::Numbers Numbers(int inFlight, int limit, int account, int peak, long long made, long long daily)
{
    ScreenScraperLiveSource::Numbers numbers;
    numbers.inFlight = inFlight;
    numbers.threadLimit = limit;
    numbers.accountThreads = account;
    numbers.peakInFlight = peak;
    numbers.requestsMade = made;
    numbers.dailyRemaining = daily;
    return numbers;
}

ScrapeScreenScraperStatus OnStatus()
{
    ScrapeScreenScraperStatus status;
    status.enabled = true;
    status.maxThreads = 6;
    status.threadLimit = 6;
    return status;
}

// A scrape of six games with one ScreenScraper image each, run on its own thread so that the test can look at it while its requests are held.
class HeldScrape
{
public:
    HeldScrape(const std::string& name, int accountThreads, int workers) : fixture(name), m_workers(workers)
    {
        for (int i = 1; i <= 6; ++i)
            fixture.AddGame("Game " + std::to_string(i));
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper(accountThreads, 100, 20000);
        fixture.RouteScreenScraperAnswers();
        snapshot = fixture.Snapshot();
    }
    ~HeldScrape()
    {
        fixture.http.Hold(false);
        if (m_thread.joinable())
            m_thread.join();
    }

    void Start()
    {
        fixture.http.Hold(true);
        m_thread = std::thread(&HeldScrape::Run, this);
    }
    ScrapeRunResult Finish()
    {
        fixture.http.Hold(false);
        m_thread.join();
        REQUIRE(m_result.has_value());
        REQUIRE(m_result->has_value());
        return **m_result;
    }

    TestScrapeFixture fixture;
    ScrapeProgressState progress;
    ScrapeSnapshot snapshot;

private:
    void Run()
    {
        ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(m_workers));
        m_result = engine.Run(snapshot, fixture.neverCancel, &progress);
    }

    int m_workers;
    std::thread m_thread;
    std::optional<std::expected<ScrapeRunResult, GenericData::Error>> m_result;
};

// A cache fill run on its own thread.
struct FillThread
{
    ScreenScraperCacheFill& fill;
    const ScrapeSnapshot& snapshot;
    const std::atomic<bool>& cancel;
    ScrapeProgressState& progress;
    std::optional<std::expected<ScreenScraperCacheFillResult, GenericData::Error>>& result;

    void Run() { result = fill.Run(snapshot, cancel, &progress); }
};

} // namespace

TEST_CASE("The progress line says nothing until the limits are known, and says when ScreenScraper is off")
{
    ScrapeProgressState state;
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()).empty());
    CHECK(ScrapeProgressText::Scrape(state.Get()) == "Starting");

    ScrapeScreenScraperStatus off;
    off.enabled = false;
    off.disabledReason = "the login was refused";
    state.OnScreenScraperStatus(off);
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: off (the login was refused)");
    CHECK(ScrapeProgressText::ScreenScraperSummary(off) == "ScreenScraper: off (the login was refused)");
}

TEST_CASE("The progress line shows the threads busy, the peak, the requests and the daily remainder while the run is on")
{
    ScrapeProgressState state;
    state.OnStarted(10, 5);
    state.OnScreenScraperStatus(OnStatus());
    // Before the live numbers: the limits only.
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: on");

    FakeLive live;
    live.numbers = Numbers(3, 6, 6, 4, 120, 49880);
    state.OnScreenScraperLive(&live);
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: 3 of 6 threads busy (peak 4), 120 requests, 49880 left today");

    // The numbers change without any call to the sink.
    live.numbers = Numbers(5, 6, 6, 5, 121, 49879);
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: 5 of 6 threads busy (peak 5), 121 requests, 49879 left today");

    // No daily limit: the last part is left out. One request: singular.
    live.numbers = Numbers(1, 6, 6, 1, 1, -1);
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: 1 of 6 threads busy (peak 1), 1 request");

    // The user lowered the number of threads.
    live.numbers = Numbers(3, 3, 6, 3, 40, 100);
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: 3 of 3 threads busy (peak 3, account allows 6), 40 requests, 100 left today");

    // The scrape line adds the workers once they are known; the fill's does not.
    CHECK(ScrapeProgressText::Scrape(state.Get()).find("workers") == std::string::npos);
    ScrapeScreenScraperStatus withWorkers = OnStatus();
    withWorkers.workerThreads = 4;
    state.OnScreenScraperStatus(withWorkers);
    CHECK(ScrapeProgressText::Scrape(state.Get()).ends_with("ScreenScraper: 3 of 3 threads busy (peak 3, account allows 6), 40 requests, 100 left today | 4 workers"));
    CHECK(ScrapeProgressText::Fill(state.Get()).ends_with("100 left today"));

    // The run ends: the sink keeps the last numbers with nothing in flight, and never reads the source again.
    live.numbers = Numbers(2, 6, 6, 4, 130, 49870);
    state.OnScreenScraperLive(nullptr);
    live.numbers = Numbers(9, 9, 9, 9, 999, 1);
    const ScrapeProgressState::View after = state.Get();
    CHECK(after.liveKnown);
    CHECK(ScrapeProgressText::ScreenScraper(after) == "ScreenScraper: 0 of 6 threads busy (peak 4), 130 requests, 49870 left today");
}

TEST_CASE("The progress line is not read from a source that is gone")
{
    ScrapeProgressState state;
    state.OnScreenScraperStatus(OnStatus());
    {
        FakeLive live;
        live.numbers = Numbers(1, 6, 6, 2, 7, -1);
        state.OnScreenScraperLive(&live);
        state.OnScreenScraperLive(nullptr);
    }
    CHECK(ScrapeProgressText::ScreenScraper(state.Get()) == "ScreenScraper: 0 of 6 threads busy (peak 2), 7 requests");
}

TEST_CASE("The final line says what the run used")
{
    ScrapeScreenScraperStatus status;
    status.enabled = true;
    status.maxThreads = 6;
    status.threadLimit = 6;
    status.peakInFlight = 4;
    status.requestsMade = 120;
    status.requestsPerMinute = 60;
    status.dailyRemaining = 49880;
    CHECK(ScrapeProgressText::ScreenScraperSummary(status) ==
          "ScreenScraper: on (account allows 6 threads; at most 4 were busy at once; 120 requests made; 60 requests a minute allowed; 49880 requests left today)");

    status.requestsPerMinute = 0;
    status.dailyRemaining = -1;
    status.threadLimit = 3;
    status.peakInFlight = 1;
    status.requestsMade = 1;
    CHECK(ScrapeProgressText::ScreenScraperSummary(status) ==
          "ScreenScraper: on (account allows 6 threads, limited to 3 here; at most 1 was busy at once; 1 request made)");

    ScrapeRunResult run;
    run.screenScraper = status;
    const std::string report = ScrapeReport::Text(run, "Example", "2026-12-28");
    CHECK(report.find("ScreenScraper: on (account allows 6 threads, limited to 3 here; at most 1 was busy at once; 1 request made)\n") != std::string::npos);
    CHECK(ScrapeLogText::Headline("Scrape", run).find("; ScreenScraper: on (account allows 6 threads, limited to 3 here;") != std::string::npos);

    run.screenScraper.enabled = false;
    run.screenScraper.disabledReason = "the daily limit was reached";
    CHECK(ScrapeReport::Text(run, "Example", "2026-12-28").find("ScreenScraper: off (the daily limit was reached)\n") != std::string::npos);
}

TEST_CASE("A scrape with 4 workers and an account of 6 threads has at most 4 requests in flight, and says so")
{
    HeldScrape scrape("ThreadsScrape", 6, 4);
    scrape.Start();
    REQUIRE(scrape.fixture.http.WaitForInFlight(4, Patience));

    // With the requests held, the workers are all busy and no more than 4 requests are under way (today's behaviour: the workers bound it).
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(scrape.fixture.http.InFlightNow() == 4);
    const ScrapeProgressState::View during = scrape.progress.Get();
    REQUIRE(during.liveKnown);
    CHECK(during.live.inFlight == 4);
    CHECK(during.live.threadLimit == 6);
    CHECK(during.live.peakInFlight == 4);
    CHECK(ScrapeProgressText::Scrape(during).find("ScreenScraper: 4 of 6 threads busy (peak 4), 4 requests, 19896 left today") != std::string::npos);
    CHECK(ScrapeProgressText::Scrape(during).ends_with(" | 4 workers"));

    const ScrapeRunResult run = scrape.Finish();
    CHECK(run.screenScraper.enabled);
    CHECK(run.screenScraper.maxThreads == 6);
    CHECK(run.screenScraper.threadLimit == 6);
    CHECK(run.screenScraper.workerThreads == 4);
    CHECK(run.screenScraper.peakInFlight == 4);
    CHECK(run.screenScraper.peakInFlight <= run.screenScraper.threadLimit);
    CHECK(run.screenScraper.requestsMade > 0);
    CHECK(static_cast<std::size_t>(run.screenScraper.requestsMade) == scrape.fixture.http.Count("jeuInfos.php") + scrape.fixture.http.Count("mediaJeu.php"));
    CHECK(scrape.fixture.http.MaxConcurrent() <= 4);
    CHECK(scrape.fixture.throttle.PeakInFlight() == 4);

    const std::string report = ScrapeReport::Text(run, "Example", "2026-12-28");
    CHECK(report.find(std::format("ScreenScraper: on (account allows 6 threads; at most 4 were busy at once; {} requests made;", run.screenScraper.requestsMade)) !=
          std::string::npos);

    // After the run: the last numbers, nothing in flight.
    const ScrapeProgressState::View after = scrape.progress.Get();
    CHECK(after.liveKnown);
    CHECK(after.live.inFlight == 0);
    CHECK(after.live.peakInFlight == 4);

    // The throttle may serve a later run: its counters start again.
    const ScrapeRunResult again = scrape.fixture.Run(scrape.snapshot, 1);
    CHECK(again.screenScraper.peakInFlight <= 1);
    CHECK(again.screenScraper.requestsMade < run.screenScraper.requestsMade);
}

TEST_CASE("A scrape never has more requests in flight than the throttle allows, and a user cap shows in the line")
{
    HeldScrape scrape("ThreadsCap", 6, 4);
    scrape.fixture.throttle.SetUserThreadCap(2);
    scrape.Start();
    REQUIRE(scrape.fixture.http.WaitForInFlight(2, Patience));
    // The other two workers wait for a permit.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(scrape.fixture.http.InFlightNow() == 2);
    const ScrapeProgressState::View during = scrape.progress.Get();
    CHECK(during.live.inFlight == 2);
    CHECK(ScrapeProgressText::ScreenScraper(during) == "ScreenScraper: 2 of 2 threads busy (peak 2, account allows 6), 2 requests, 19898 left today");

    const ScrapeRunResult run = scrape.Finish();
    CHECK(run.screenScraper.peakInFlight == 2);
    CHECK(run.screenScraper.threadLimit == 2);
    CHECK(run.screenScraper.maxThreads == 6);
    CHECK(scrape.fixture.http.MaxConcurrent() <= 2);
    CHECK(ScrapeProgressText::ScreenScraperSummary(run.screenScraper).find("account allows 6 threads, limited to 2 here; at most 2 were busy at once;") !=
          std::string::npos);
}

TEST_CASE("A scrape without ScreenScraper reports it off and shows no thread numbers")
{
    TestScrapeFixture fixture("ThreadsOff");
    fixture.AddGame("Mystic Quest");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    ScrapeProgressState progress;
    const ScrapeRunResult run = fixture.Run(fixture.Snapshot(), 1, nullptr, &progress);
    CHECK_FALSE(run.screenScraper.enabled);
    CHECK(run.screenScraper.requestsMade == 0);
    CHECK_FALSE(progress.Get().liveKnown);
    CHECK(ScrapeProgressText::Scrape(progress.Get()).find("ScreenScraper: off (it is not set up)") != std::string::npos);
}

TEST_CASE("A cache fill uses as many threads as the account allows, and says so")
{
    TestScrapeFixture fixture("ThreadsFill");
    for (int i = 1; i <= 6; ++i)
        fixture.AddGame("Game " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper(3, 0, 20000);
    fixture.RouteScreenScraperAnswers();
    auto built = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::CacheFill);
    REQUIRE(built.has_value());

    ScreenScraperCacheFillInputs inputs;
    inputs.screenScraper = fixture.screenScraper.get();
    inputs.throttle = &fixture.throttle;
    inputs.screenScraperMaxThreads = 3;
    inputs.screenScraperCache = fixture.shards.get();
    inputs.cacheRoot = fixture.cacheRoot;
    ScreenScraperCacheFillOptions options;
    options.engine = TestScrapeFixture::Options(1);
    ScrapeProgressState progress;
    std::optional<std::expected<ScreenScraperCacheFillResult, GenericData::Error>> result;
    ScreenScraperCacheFill fill(inputs, options);

    fixture.http.Hold(true);
    FillThread filling{fill, *built, fixture.neverCancel, progress, result};
    std::thread worker(&FillThread::Run, &filling);
    const bool reached = fixture.http.WaitForInFlight(3, Patience);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const int inFlight = fixture.http.InFlightNow();
    const ScrapeProgressState::View during = progress.Get();
    fixture.http.Hold(false);
    worker.join();

    REQUIRE(reached);
    CHECK(inFlight == 3);
    CHECK(during.live.inFlight == 3);
    CHECK(ScrapeProgressText::Fill(during).find("ScreenScraper: 3 of 3 threads busy (peak 3), 3 requests, 19997 left today") != std::string::npos);
    CHECK(ScrapeProgressText::Fill(during).find("workers") == std::string::npos);

    REQUIRE(result.has_value());
    REQUIRE(result->has_value());
    const ScreenScraperCacheFillResult& done = **result;
    CHECK(done.counts.done == 6);
    CHECK(done.screenScraper.enabled);
    CHECK(done.screenScraper.maxThreads == 3);
    CHECK(done.screenScraper.workerThreads == 3);
    CHECK(done.screenScraper.peakInFlight == 3);
    CHECK(done.screenScraper.requestsMade == 6);
    const std::string line = ScrapeLogText::FillStatusLine("Fill", done);
    CHECK(line.find("ScreenScraper: on (account allows 3 threads; at most 3 were busy at once; 6 requests made; 19994 requests left today)") != std::string::npos);
}
