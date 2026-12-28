# ScreenScraper thread visibility

## Goal

The user has about 6 ScreenScraper threads and the scraping dialog did not show whether they were used. Make the use visible: how many
requests are in flight now, the account's limit, the peak, the requests made and what is left today, live in the progress dialog and
as a summary in the report, the Output panel and the cache fill's status line. This part does not change how many threads or workers run.

## Plan

1. `ScreenScraperThrottle`: `PeakInFlight()`, `RequestsMade()`, `ResetCounters()`, `Live()` (a `ScreenScraperLiveSource`).
2. `ScrapeProgressSink::OnScreenScraperLive(source)`; `ScrapeProgressState::Get()` reads the source live, keeps a last copy when the run ends.
   `ScrapeRunState::StartLive` / `EndLive` / `SetWorkerThreads`; the engine and the fill call them.
3. `ScrapeScreenScraperStatus` gains `threadLimit`, `peakInFlight`, `requestsMade`, `workerThreads`; `ScrapeProgressText::ScreenScraper`
   (live line) and `ScreenScraperSummary` (final line, used by `ScrapeReport`, `ScrapeLogText`).
4. Tests: `ScreenScraperThreadUseTests.cpp`, new cases in `ScreenScraperThrottleTests.cpp`; `TestScrapeHttp::Hold` blocks requests.
5. `Docs/Design/Scraping.md`: "How many requests run at once", "What the progress line and the report show".

## Status

- [x] Throttle counters and tests
- [x] Live source, progress state, texts
- [x] Report, Output panel and fill status line
- [x] Tests, design document

## Notes / Open questions

- Raising the scrape's concurrency (workers up to the account's limit, work handed out per game) is a separate decision awaiting the user.
- No thousands separator helper exists in the project, so numbers are plain.
