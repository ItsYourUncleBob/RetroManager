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

## Part 2: as many workers as the account allows, work per game

The user approved changing how a scrape runs in parallel.

1. `ScrapeEngine::WorkerCount`: at least `workerThreads` (4); with ScreenScraper in use the throttle's limit + `workerAllowance` (2), at most
   `maxWorkerThreads` (16), never more than the work units; `exactWorkerThreads` forces the configured number (the test fixture sets it).
2. The unit of work is a game with all its slots (one worker, in order) and a system's own slots (one unit per system). The slot totals,
   progress and slot rules are unchanged. `SnapshotOrder` sorts the results, learned ids and Pixelcade review list back into snapshot order.
3. Tests: `ScreenScraperThreadUseTests.cpp` (worker count rule, peak reaches the account's limit and not above, user cap 2, account of 1, two
   games with three slots on two workers, order across 20 runs, cancel, no ScreenScraper). Repeated runs of the scrape suites for races.
4. Design document: "How many requests run at once".

## Status

- [x] Throttle counters and tests
- [x] Live source, progress state, texts
- [x] Report, Output panel and fill status line
- [x] Tests, design document
- [x] Part 2: worker count rule, work per game, ordering, tests, design document

## Notes / Open questions

- Raising the scrape's concurrency (part 2 below) was a separate decision; the user approved it ("Yes, apply both of those thread changes.").
- No thousands separator helper exists in the project, so numbers are plain.

## Outcome

Closed on 2026-12-28 with stage 8, at the user's request. The progress line and the final report of a scrape and of a cache fill now
show how many ScreenScraper threads are busy, the peak, and the requests made; a scrape starts the account's thread limit plus two
workers (at least 4, at most 16) and hands out work game by game. The request limiter is unchanged. Design: `Docs/Design/Scraping.md`,
"How many requests run at once".

The user asked the question that started this, approved both changes ("Yes, apply both of those thread changes."), scraped snes
afterwards and reported "Everything looks great."

Not reported by anyone: the peak the new progress line and report showed on the user's real scrape. In tests the peak reaches exactly
the account's limit and never exceeds it; no agent measured it against the real service.

Left alone: numbers have no thousands separators; LaunchBox downloads still go one at a time; a cache save briefly holds all workers.
