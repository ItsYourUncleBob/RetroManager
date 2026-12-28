# Stage 6: scraper core and cache

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 6, decisions D22 to D24 and D28. Facts about the old code:
`Docs/PlanningDocs/SourceSurvey.md`, sections 4.2 and 4.3.

## Goal

Scrape the configured images for the project's games from ScreenScraper and LaunchBox, using the scrape cache the
old RetroScraper built, so that nothing already cached is downloaded again. ScreenScraper is asked last and only
for included games (D24). After this stage the scraped tree of a project is filled by RetroManager.

## What the user decided for this stage (2026-12-27)

- The ScreenScraper developer credentials are copied from the old tool's local header into
  `App/Src/Scraper/ScreenScraper/ScreenScraperDevCredentials.local.h`, which git ignores (`*.local.h`). Without
  that file ScreenScraper is disabled and LaunchBox still works. The values are never printed, logged or committed.
- Real requests to ScreenScraper and LaunchBox are allowed in development. They stay modest: the account's own
  limits as read from the API, small samples, answers cached, client name `RetroManager`, no personal details.
  Tests that need the network or the real cache are optional (environment variables); the normal test run is
  deterministic and offline.
- The login stored by the old tool in Windows Credential Manager is reused (same target name).
- Cache locations (ignored by git or outside the repository; never named in a tracked file): a read-only master
  copy of the old cache, and a working copy under `LocalTestData/` that may be read, written and deleted.
  Everything that writes uses the working copy.
- miniz is already part of the library; no new dependency.
- The whole stage is built, LaunchBox included (step 4).
- D28: LaunchBox becomes a second text-metadata source in stage 10. The LaunchBox index of this stage is written
  so that fields can be added (versioned, rebuilt from `Metadata.xml` on a version change).

## Plan

1. **Library (GenericDataEditor, own task document there).** HTTP: redirects, download to a file with progress
   and cancel, a byte limit for partial downloads, decompression, connection reuse, plain `http://`. A login
   store (user name and password under a name) on Windows Credential Manager, readable by and from the old tool.
2. **Cache format and stores** (`App/Src/Scraper/Cache`). `QtStreamReader` / `QtStreamWriter` (the `QDataStream`
   subset of survey 4.2); `MediaCacheStore`, `ScreenScraperCacheStore`; safety rules of plan 7.3 (an unreadable
   file is never overwritten, atomic saves, a lock file); cache paths (`FsSafe`, storage locations); the mapping
   between the cache's platform integers and system ids (`CacheId` in `Systems.json`). `CacheDump` command-line
   program. **First check: every file of the real cache is read, written again and compared byte for byte.**
3. **ScreenScraper** (`App/Src/Scraper/ScreenScraper`). Client on the library's HTTP client (`ssuserInfos`,
   `jeuInfos`, `systemesListe`, media URLs built at the moment of use and never stored), error classification,
   media type and region tables, developer credentials, user login, request throttle (threads, per minute, per
   day from the account). Raw `jeuInfos` answers kept under `ScreenScraperCache/Raw/`.
4. **LaunchBox** (`App/Src/Scraper/LaunchBox`). Download `Metadata.zip` (once; refresh on request), unpack with
   miniz, index the image records per game (type, region, file name, CRC) beside the name index of stage 4;
   lookup by normalised name, arcade by ROM name first; image URLs.
5. **Scrape job** (`App/Src/Scraper`). From `ScraperManager` and `ScraperWorker`: requests per fallback level,
   candidates from both sources, dimension peek and ranking, download, cache and model update in one undo step,
   retry passes, `Locked` respected, scrape report. `ScraperGame` maintenance and `CacheName`. Identification by
   hash for games without a gamelist.
6. **Cache-fill job** (D24): included games of a scope not yet in the ScreenScraper cache, one lookup each,
   resumable, "not found" remembered, within the account's limits.
7. **UI** (`App/Src/Views`). Scrape (project, system, game), Scrape System Images, Fill ScreenScraper Cache,
   ScreenScraper Account dialog, progress.
8. **Real trial** on the working copy with the user's trial project: no downloads for cached media, new media
   lands in the cache, `CacheDump` shows it. Measurements.
9. **Documents**: `Docs/Design/Scraping.md`, `Docs/Design/ScrapeCache.md`, README, `CLAUDE.md` notes.

## Status

- [x] Developer credentials file in place and ignored
- [x] 1 Library HTTP additions and login store
- [x] 2 Cache format, stores, `CacheDump`, byte-for-byte check on the real cache (2026-12-27; `Docs/Design/ScrapeCache.md`)
- [x] 3 ScreenScraper client, tables, credentials, throttle (design: `Docs/Design/ScreenScraper.md`)
- [x] 4 LaunchBox download, unpack, image index (2026-12-27; `Docs/Design/LaunchBox.md`)
- [x] 5 Scrape job (2026-12-27; engine, snapshot, applier, report; `Docs/Design/Scraping.md`)
- [x] 6 Cache-fill job (2026-12-27; `ScreenScraperCacheFill`)
- [x] 7 UI (2026-12-27; `RetroScrapeCommands`, `RetroScreenScraperAccountDialog`, jobs under the progress dialog; UI part of `Docs/Design/Scraping.md`; library: `GDETextField` password mode. Apply runs synchronously on the main thread; `ScrapeScopeRequest::romFolder` is left empty from the UI)
- [x] 8 Real trial and measurements (2026-12-27; figures in `Docs/Design/Scraping.md`, "Measurements". Through the core path with the real
      services; the UI commands have only run against fake services, the user's trial is the first real run through the UI)
- [x] 9 Documents (design documents, README; `CLAUDE.md` wording proposed to the user, not edited)
- [ ] Exit: with the cache copy, a project's systems scrape with no downloads for media already cached; new media
      downloads into the cache; the scraped tree and scrape report show the result; `CacheDump` shows the new
      records

## Notes / Open questions

- Waiting for the user's trial before the stage is closed and pushed. Known gaps: cancelling a cache fill drops the answers still in flight
  (they are asked again on the next run); the UI does not pass a ROM folder, so ROM sizes are not sent to ScreenScraper; applying a very large
  result runs on the main thread; the arcade name rule (exact names only) has not met real arcade data; the trial project's own configuration
  asks only for box fronts, which the old cache hardly holds (open question to the user: hand-set, or should it mirror the old slots).
- The user still opens a rewritten cache copy with the old RetroScraper to confirm it reads it (plan, step 2).
- Step 4: one pass over `Metadata.xml` builds the stage 4 name index and the image index (`LaunchBoxIndexBuilder::Build` takes an extra sink);
  the scraper keeps the old tool's name rules (not the filter's) and its index equals the old `lbindex.dat` of the same data record for record.
  `CMakeLists.txt` gained the `App/Src/Scraper` globs and `GDNet` for `RetroManagerCore`; the other steps need the same two lines. Not done:
  the scrape job, the UI commands (the task classes are ready), the text metadata of D28.
- Whether imported media keeps the source's layout or is renamed at export is still open from stage 5 (stage 9).
- Step 2, facts found on the real cache (2026-12-27; no names): `MediaCache.dat` version 4, 40,501 records; 37 shards, 36 of version 4 (3,713
  games) and one of version 3 (the old tool drops such a shard on load, and so does the new code). Every version 4 file is re-serialised
  identical to the byte, also through the real load and save path. The file has many null strings and no empty ones, no non-BMP text, no unpaired
  surrogates; every QDateTime is local time (specification 0) and plausible; 47 records have an absolute storage location. Folder names in the
  cache are the system ids (`CacheId` and folder name agree for all 39 old platforms). The system id of a not-found game is null.
- Step 2, decisions: a QString is `CacheString` (UTF-8 text plus a null flag; WTF-8 for unpaired surrogates); the stores keep the raw enum and
  platform integers; record order is file order (media: id order, shards: file order, new entries last, because the old shard order came from a
  `QHash`); an older shard version is dropped as the old tool does, every other unreadable file is an Error and is never overwritten.
- Step 2, left for later steps: the LaunchBox index (`lbindex.dat`), `ScreenScraperCache/Raw/`, the `CacheMigration` of the old `.gdeprj`
  (not ported, not needed), and the test with the old RetroScraper opening a cache RetroManager changed (user, on a copy).
- Step 3: the client, parser, tables, throttle, account, raw store and developer-credential
  decoding are in `App/Src/Scraper/ScreenScraper`, with offline tests. A real check (a handful of requests) confirmed the account limits are
  read from `ssuserInfos`, three well-known games are found by file name and system alone, a media file downloads as a PNG, and a saved raw
  answer holds none of the credentials. The account allows 6 threads, a per-minute limit far above what a run reaches, and 100,000
  requests a day. A raw answer can be large (about 600 KB for a popular game, mostly ROM-hack and ROM lists).
- All 39 ScreenScraper ids of the old platform table equal `ScreenScraperId` in `Systems.json`; the table has 28 more systems.
- Steps 5 and 6: everything is in `App/Src/Scraper/Scrape/` (`RetroManagerCore`, no UI). The UI step builds on `ScrapeServices::Create`,
  `ScrapeSnapshotBuilder::Build`, `ScrapeEngine::Run`, `ScrapeResultApplier::Apply`, `ScrapeReport`, `ScreenScraperCacheFill::Run`. Deviations from the old
  tool are listed in `Docs/Design/Scraping.md`. Not done (stage 7): alternatives, re-evaluating best matches, cache verification, cross-game location repair,
  bulk classify, exhaustive mode. The optional real-data test is `App/Tests/RealScrapeTests.cpp` (environment variables in its header). Real check on the
  working copy of the cache with the trial project, typical configuration (screenshot, box front, logo with a box-front fallback): with no network, 75
  slots of 25 games answered from the cache in 0.12 s and no request attempted; one network run for 25 games and 75 slots made 61 requests (50 LaunchBox
  images, 5 ScreenScraper game infos, 6 ScreenScraper images), 67 MB of bodies, 56 downloads and 19 copies, 75 new records and files in 20.6 s;
  `CacheDump verify` still found every file identical, and the same scope again made no request. The project's own configuration (a dimension search for
  the box front) was run only without the network (it needs many more requests on a cold cache); the network run used the typical configuration.

## Outcome

Closed 2026-12-27. All nine steps are built and were checked on the final code: the library's and this repository's Debug tests pass, the
headless check passes with the recorded UI output unchanged, and Release builds. The figures of the real runs are in
`Docs/Design/Scraping.md` ("Measurements").

The user reviewed the stage report, said it looks good and asked for the commit and push. Not reported by the user at closing:

- the result of the trial through the UI (the commands had only run against fake services before it);
- the old RetroScraper opening a cache that RetroManager rewrote;
- whether the trial project's scraper configuration (box fronts only) was set by hand or should mirror the old slots.

Answered by the user on 2026-12-28, after stage 7:

- The trial through the UI happened during stage 7; what it found is in `2026-12-27-scraper-views.md`.
- The project's scraper configuration stays as it is: that it holds types the user does not often use makes it a better test of
  ScreenScraper and LaunchBox. It is not changed to mirror the old slots.
- The user does not expect to use RetroScraper again, so the old program opening a cache that RetroManager changed will not be tried
  and is no longer a requirement. The cache keeps its existing format, and the read, rewrite and compare check stays.

Left as they are (see Notes): a cancelled cache fill drops the answers still in flight, the UI passes no ROM folder, a very large result is
applied on the main thread, the arcade name rule has not met real arcade data. Stage 7 (the scraper views) follows.
