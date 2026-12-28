// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <thread>

#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/ScreenScraper/ScreenScraperFakeClock.h"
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

// The slots that got their image (every game's answer has the same image, so some are copied from the cache).
std::size_t Got(const ScrapeRunResult& run)
{
    return TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) + TestScrapeFixture::Count(run, ScrapeOutcome::FromCache);
}

ScrapeScreenScraperStatus OnStatus()
{
    ScrapeScreenScraperStatus status;
    status.enabled = true;
    status.maxThreads = 6;
    status.threadLimit = 6;
    return status;
}

// The options a person's run has (workers by the account's limit), or exactly `workers`.
ScrapeEngineOptions RunOptions(int workers)
{
    ScrapeEngineOptions options = TestScrapeFixture::Options(workers > 0 ? workers : 4);
    options.exactWorkerThreads = workers > 0;
    return options;
}

// A scrape of games with ScreenScraper images, run on its own thread so that the test can look at it while its requests are held.
class HeldScrape
{
public:
    // workers 0: the default rule (not exact).
    HeldScrape(const std::string& name, int accountThreads, int workers, int games = 6, int slotsPerGame = 1) : fixture(name), m_options(RunOptions(workers))
    {
        for (int i = 1; i <= games; ++i)
            fixture.AddGame("Game " + std::to_string(i));
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        if (slotsPerGame >= 2)
            fixture.AddSlot("Cart", GameImageMediaType::CartFront, ImageSource::ScreenScraperOnly);
        if (slotsPerGame >= 3)
            fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperOnly);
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
        ScrapeEngine engine(fixture.Inputs(), m_options);
        m_result = engine.Run(snapshot, fixture.neverCancel, &progress);
    }

    ScrapeEngineOptions m_options;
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

TEST_CASE("A scrape with exactly 4 workers and an account of 6 threads has at most 4 requests in flight, and says so")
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

TEST_CASE("The number of workers: the configured count, raised to the account's limit plus the allowance, bounded")
{
    ScreenScraperFakeClock clock;
    ScreenScraperThrottle throttle(clock);
    ScreenScraperUserInfo info;
    info.valid = true;
    info.maxThreads = 6;
    throttle.Configure(info);
    ScrapeEngineOptions options;
    CHECK(options.workerThreads == 4);
    CHECK(options.workerAllowance == 2);
    CHECK(options.maxWorkerThreads == 16);

    // ScreenScraper in use: limit 6 + 2.
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 100) == 8);
    // Never more than the work units, at least 1.
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 3) == 3);
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 0) == 1);
    // A user cap lowers the limit, but the configured count is the least.
    throttle.SetUserThreadCap(1);
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 100) == 4);
    throttle.SetUserThreadCap(0);
    // A big account is bounded.
    info.maxThreads = 40;
    throttle.Configure(info);
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 100) == 16);
    // A configured count above the bound is kept.
    options.workerThreads = 20;
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 100) == 20);
    options.workerThreads = 4;
    // Without ScreenScraper: the configured count. Exact: the configured count whatever the account allows.
    CHECK(ScrapeEngine::WorkerCount(options, nullptr, 100) == 4);
    options.exactWorkerThreads = true;
    CHECK(ScrapeEngine::WorkerCount(options, &throttle, 100) == 4);
}

TEST_CASE("A scrape uses as many ScreenScraper threads as the account allows, and no more")
{
    HeldScrape scrape("ThreadsAccount", 6, 0, 12);
    scrape.Start();
    REQUIRE(scrape.fixture.http.WaitForInFlight(6, Patience));
    // 8 workers (6 + 2): six hold a permit, two wait for one.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(scrape.fixture.http.InFlightNow() == 6);
    const ScrapeProgressState::View during = scrape.progress.Get();
    CHECK(ScrapeProgressText::Scrape(during).find("ScreenScraper: 6 of 6 threads busy (peak 6), 6 requests, 19894 left today") != std::string::npos);
    CHECK(ScrapeProgressText::Scrape(during).ends_with(" | 8 workers"));

    const ScrapeRunResult run = scrape.Finish();
    CHECK(run.screenScraper.workerThreads == 8);
    CHECK(run.screenScraper.peakInFlight == 6);
    CHECK(scrape.fixture.http.MaxConcurrent() <= 6);
    CHECK(Got(run) == 12);
}

TEST_CASE("With a user cap of 2 a scrape never has more than 2 requests in flight, with the default workers")
{
    HeldScrape scrape("ThreadsCap2", 6, 0, 8);
    scrape.fixture.throttle.SetUserThreadCap(2);
    scrape.Start();
    REQUIRE(scrape.fixture.http.WaitForInFlight(2, Patience));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(scrape.fixture.http.InFlightNow() == 2);
    const ScrapeRunResult run = scrape.Finish();
    CHECK(run.screenScraper.peakInFlight == 2);
    CHECK(scrape.fixture.http.MaxConcurrent() <= 2);
    CHECK(Got(run) == 8);
}

TEST_CASE("With an account of one thread everything still completes, one request at a time")
{
    TestScrapeFixture fixture("ThreadsOne");
    for (int i = 1; i <= 6; ++i)
        fixture.AddGame("Game " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.AddSlot("Cart", GameImageMediaType::CartFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper(1, 0, 20000);
    fixture.RouteScreenScraperAnswers();
    ScrapeEngine engine(fixture.Inputs(), RunOptions(0));
    auto run = engine.Run(fixture.Snapshot(), fixture.neverCancel, nullptr);
    REQUIRE(run.has_value());
    CHECK(Got(*run) == 12);
    CHECK(run->screenScraper.peakInFlight == 1);
    CHECK(fixture.http.MaxConcurrent() <= 1);
}

TEST_CASE("The slots of a game go to one worker: two games with three slots on two workers are asked at the same time, each once")
{
    HeldScrape scrape("ThreadsPerGame", 6, 2, 2, 3);
    scrape.Start();
    // Slot by slot, the two workers would take two slots of one game and the second would wait for the first one's answer: one request in flight.
    REQUIRE(scrape.fixture.http.WaitForInFlight(2, Patience));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(scrape.fixture.http.InFlightNow() == 2);
    const ScrapeRunResult run = scrape.Finish();
    CHECK(scrape.fixture.http.Count("jeuInfos.php") == 2);
    CHECK(run.slots.size() == 6);
    // The made-up answer has box and cart images, no clear logo.
    CHECK(Got(run) == 4);
}

TEST_CASE("The results come back in the order of the snapshot whatever the thread timing")
{
    std::string first;
    for (int round = 0; round < 20; ++round)
    {
        CAPTURE(round);
        TestScrapeFixture fixture("ThreadsOrder");
        for (int i = 1; i <= 10; ++i)
            fixture.AddGame("Game " + std::to_string(i));
        fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        fixture.AddSlot("Cart", GameImageMediaType::CartFront, ImageSource::ScreenScraperOnly);
        fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperOnly);
        fixture.NoLaunchBox();
        fixture.UseScreenScraper(4, 0, 20000);
        fixture.RouteScreenScraperAnswers();
        ScrapeEngine engine(fixture.Inputs(), RunOptions(round % 2 == 0 ? 0 : 3));
        auto result = engine.Run(fixture.Snapshot(), fixture.neverCancel, nullptr);
        REQUIRE(result.has_value());
        ScrapeRunResult run = std::move(*result);
        REQUIRE(run.slots.size() == 30);
        run.seconds = 0.0;
        run.screenScraper.workerThreads = 0;
        run.screenScraper.peakInFlight = 0;
        std::sort(run.notes.begin(), run.notes.end());
        std::string text;
        for (const ScrapeSlotResult& slot : run.slots)
            text += slot.gameName + "/" + slot.slotName + "\n";
        for (const ScrapeLearnedGameId& learned : run.learnedIds)
            text += "learned " + learned.gameName + "\n";
        // (The outcomes are not compared: every game's answer has the same image, so which game downloads it and which copies it from the cache
        // depends on the timing, as it did before.) The report is made from the same results in the same order.
        CHECK(ScrapeReport::Text(run, "Example", "2026-12-28").find("Game 1") != std::string::npos);
        if (round == 0)
        {
            first = text;
            // The order of the snapshot: game by game, slot by slot.
            CHECK(run.slots.front().gameName == "Game 1");
            CHECK(run.slots.front().slotName == "Box");
        }
        else
            CHECK(text == first);
    }
}

TEST_CASE("A cancel in the middle of a scrape ends it and hands over what finished")
{
    TestScrapeFixture fixture("ThreadsCancel");
    for (int i = 1; i <= 12; ++i)
        fixture.AddGame("Game " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.AddSlot("Cart", GameImageMediaType::CartFront, ImageSource::ScreenScraperOnly);
    fixture.NoLaunchBox();
    fixture.UseScreenScraper(4, 0, 20000);
    fixture.RouteScreenScraperAnswers();
    std::atomic<bool> cancel{false};
    fixture.http.CancelAfter(3, &cancel);
    ScrapeEngine engine(fixture.Inputs(), RunOptions(0));
    auto run = engine.Run(fixture.Snapshot(), cancel, nullptr);
    REQUIRE(run.has_value());
    CHECK(run->cancelled);
    CHECK(run->slots.size() == 24);
    CHECK(TestScrapeFixture::Count(*run, ScrapeOutcome::Skipped) > 0);
    CHECK(TestScrapeFixture::Count(*run, ScrapeOutcome::Downloaded) < 24);
}

TEST_CASE("Without ScreenScraper a scrape starts the configured number of workers")
{
    TestScrapeFixture fixture("ThreadsNoSs");
    for (int i = 1; i <= 6; ++i)
        fixture.AddGame("Game " + std::to_string(i));
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    ScrapeProgressState progress;
    ScrapeEngine engine(fixture.Inputs(), RunOptions(0));
    auto run = engine.Run(fixture.Snapshot(), fixture.neverCancel, &progress);
    REQUIRE(run.has_value());
    CHECK(run->screenScraper.workerThreads == 4);
    CHECK(progress.Get().screenScraper.workerThreads == 4);
}
