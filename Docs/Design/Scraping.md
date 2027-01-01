# Scraping

How a scrape and a ScreenScraper cache fill work (stage 6, steps 5 and 6). The code is in `App/Src/Scraper/Scrape/` and is part of
`RetroManagerCore` (no UI). The cache it writes is described in `ScrapeCache.md`, the two sources in `ScreenScraper.md` and `LaunchBox.md`.
Jobs, commands and dialogs (step 7) are built on the classes below; they add no scraping logic.

## Pipeline

```
 project (main thread)          engine (worker threads, no model access)        project (main thread)
 ScrapeSnapshotBuilder  ->  ScrapeSnapshot  ->  ScrapeEngine::Run  ->  ScrapeRunResult  ->  ScrapeResultApplier
                                                  |  ScrapeProgressSink                      ScrapeReport
                                                  v
                                          MediaCache.dat, ScreenScraperCache shards, image files
```

1. **Snapshot** (`ScrapeSnapshotBuilder::Build(document, request, table, purpose)`): plain data, so the workers never touch the model. The scope
   is `Project`, `System`, `Games` (an explicit list) or `SystemImages`. Project and System scopes take only games that are effectively
   included (D24); an explicit list takes exactly those games. A slot is *game x media slot*: every `ScraperSystemConfig` that covers the
   system contributes its `ScraperGameMediaConfig` and the `MixGameMediaSource` of its mixes; a system gets one system slot per system image
   type (a configuration slot and a mix source of the same type are one). A slot's chain is level 0 (the slot) followed by its fallback
   children (another game media type, a `StaticFileFallback`, a `ScraperSystemMediaFallback`). A slot is left out when its own
   `ScraperGameMedia` node exists and its file exists (counted as satisfied), or when the node is `Locked`. A node whose file is gone counts
   as missing, and the applier replaces it. A reference to a missing absolute file is only noted. A system with no game in a project or system
   scope gets no system images from that scope. `CacheName` is the game's name at the first scrape and is never changed after.
2. **Engine** (`ScrapeEngine::Run(snapshot, cancel, sink)`, blocking, `workerThreads` threads): see below.
3. **Apply** (`ScrapeResultApplier::Apply`, main thread): one `GDTransaction`, so one undo step.
4. **Report** (`ScrapeReport::Text`, `ScrapeReport::Write`).

## CacheName

A game's `CacheName` is chosen once, at its first scrape, and never changes after. The snapshot builder gets a read-only `ScrapeCacheNames`
(`ScrapeServices::CacheNames()`, built from the media cache and the ScreenScraper shards when the services are made) and applies
`ScrapeCacheNames::Choose`:

1. The name the cache holds exactly as the game is called now (media records of the platform, or an entry of the system's shard).
2. Else a cache name of the same system that is the same title once bracketed groups are removed and case, accents and punctuation are ignored
   (`TitleText::RemoveBrackets` and `TitleText::NormalizeName`). One match: that name. Several: the one equal, ignoring case, to the game's name
   without brackets; then the one with the most media records; then the first alphabetically.
3. Else the game's own name.

An empty key never matches. Arcade systems only match exactly (the old cache holds MAME descriptions such as "1942 (Revision B)", where the
brackets are part of the title). Two project games (regional variants of one title) may share a `CacheName`: they share records and the folder,
as in the old tool, and the applier makes one `ScraperGame` for each. Without a `ScrapeCacheNames` (tests) rule 3 applies.

## The engine

Per slot the chain is walked lazily: level 0 first, a fallback only when the level before gave nothing.

* **Cache seed first.** Before any network, the slot looks for a record the game already has for that media type in the media cache
  (the record the user prefers wins, then the old tool's choice). A seed whose file exists satisfies the slot with no request.
  A record whose file is missing (inside the cache folder) is removed as stale and the slot is resolved live. A missing file that is
  referenced by an absolute path outside the cache is noted and never removed.
* **Source order** (`ScrapeSourceOrder`): ScreenScraperOnly is [SS]; LaunchBoxOnly is [LB]; ScreenScraperFirst is [SS, LB];
  LaunchBoxFirst and Any are [LB, SS] (Any is the project's default source, and the default of that is LaunchBoxFirst). PixelcadeOnly has
  no network source: the slot processor asks the Pixelcade index itself (see "Pixelcade" below). A dimension search uses [SS] / [LB] / [LB, SS].
* **LaunchBox** is local data: candidates come from the image index, best match first (the old tool's order), region by the slot's
  priority (the slot's override, else the project's). Downloads are limited to one at a time. An image whose URL or CRC is already in the cache
  *for the same platform* is not downloaded again: it is reused (same game: the same record; another game: a copy in that game's folder
  with its own record).
* **ScreenScraper**: the catalogue of a game comes from the shard when it is there (its age never matters in a scrape); otherwise one live
  `GameInfo` per game per run, shared by all slots and workers of that game, through the throttle. A definitive not-found is stored in the
  shard (`found=false`) and never asked again. A transient error (network, 5xx, rate limit) is retried 3 times with a backoff of
  2 s x attempt and is never cached; the slot fails with the reason and the next run tries again. A refused login, a blacklisted software
  name, a closed API, too many unrecognised requests or the daily quota switch ScreenScraper off for the rest of the run: the reason is
  reported once, and the other source goes on. The learned game id is returned to the caller (the applier sets it when the game has none; an
  existing id is never overwritten). The media URL is built at the moment of the download and is never stored, logged or reported.
* **Dimension search** (`ScrapeDimensionRanker`): when a slot asks for a size, the candidates of the source are measured by *peeking* (the
  first bytes of the file, at most 256 KB) and ranked in one of three modes. Only the winner is downloaded in full. The sizes of the losers
  are kept in the cache as *peeked-only* records (no file), so the next game with the same image does not peek again. Up to 5 candidates per
  source (16 for a dimension search) are considered.
* **Downloads** are validated: the `NOMEDIA` sentinel, an HTML error page and a truncated image (PNG without its end, fewer bytes than
  `Content-Length`) are failures. A failed download is retried twice at the same address, then the next region candidate, then the next source.
  There is a 30 s inactivity timeout. A failed download leaves no file. File names are `<type><ext>` in the game's folder, then `_0001`,
  `_0002` ... (names are reserved under the cache mutex, so workers never take the same one).
* **System images** come from `systemesListe` (asked once per run) into `<system>/_System/`. LaunchBox has none.
* **Static files** are used where they are: the result is a record with source `Local` and the absolute path.

### Threading and cache writes

Workers share a `ScrapeRunState` (cancel flag, counts, notes, ScreenScraper switch) and a `ScrapeCacheAccess`, which wraps the media store and
the shards behind one mutex. Network calls are made outside the mutex. The stores are saved every 200 changes or 60 seconds, and at the end of
the run, also after a cancel. `MediaCache.dat` and the shards are written the way `ScrapeCache.md` says (temporary file, then rename); a
crash loses at most the changes since the last save, and a file written to disk without a record is simply seen as unknown next time.
The run holds the `ScrapeCacheLock` for its whole duration. Before any work the run fails (with an `Error`, and the cache untouched) when
the cache folder does not exist, when the lock is held, or when `MediaCache.dat` is present and cannot be read.

Cancel is polled between steps and passed to the HTTP client; a cancelled run returns the results so far (the rest as `Skipped`).

### How many requests run at once

* **The unit of work is a game**: all its slots, done by one worker in order, so that they share the game's one ScreenScraper answer and no
  other worker waits for it. A system's own slots (system images) are one unit per system. Work units are handed out in snapshot order.
  Reevaluate and Alternatives runs use the same loop (the alternatives of one game are one unit).
* **The number of workers** of a scrape is `ScrapeEngineOptions::workerThreads` (4) at least. When ScreenScraper is in use it is raised to the
  throttle's limit (`EffectiveThreads()`: the account's `maxthreads`, or the user's lower cap) plus `workerAllowance` (2), so that workers busy
  with LaunchBox, Pixelcade or cache copies leave no ScreenScraper permit idle; at most `maxWorkerThreads` (16), never more than the work
  units. Without ScreenScraper it is `workerThreads`. `exactWorkerThreads` forces exactly `workerThreads` (the tests use it). The count is shown
  in the progress line ("| 8 workers") and is `ScrapeScreenScraperStatus::workerThreads`.
* The request limiter (`ScreenScraperThrottle`) stays the only authority over ScreenScraper's simultaneous, per-minute and per-day limits; a
  worker that is refused a permit waits. With an account of 6 threads up to 6 requests are in flight and never more.
* A **cache fill** starts as many workers as the throttle allows (one game each).
* **What still serialises:** LaunchBox downloads go one at a time (`ScrapeDownloader`); every access to the cache stores and every periodic save
  (every 200 changes or 60 seconds) takes the one mutex of `ScrapeCacheAccess`, so a save blocks the other workers while it runs; one
  ScreenScraper answer per game (a second asker waits for the first); the system image memo of the slot processor holds its lock while a
  system image is looked for (system images of different systems wait for each other).
* **Results** come back in the order of the snapshot (systems' own slots, then the games and their slots), whatever the timing: the engine
  sorts the slot results, the learned ids and the Pixelcade review list at the end, so the report and the single undo step are the same for
  the same input. (Which of two games with the same image downloads it and which copies it from the cache still depends on the timing.)

### What the progress line and the report show

While a scrape or a fill runs, the progress dialog reads the throttle live (the run hands it to the `ScrapeProgressState` as a
`ScreenScraperLiveSource` when it starts, and takes it back, leaving a last copy, before it returns; nothing is pushed per request):

    ScreenScraper: 3 of 6 threads busy (peak 4), 120 requests, 49880 left today | 4 workers

"3 of 6": requests in flight now and the number allowed (a user cap below the account's limit gives "(peak 3, account allows 6)"); "peak":
the most in flight at once in this run; "requests": ScreenScraper requests made in this run. Without a daily limit the last number is left out;
"| 4 workers" (the slot workers) is added for a scrape only. Off: `ScreenScraper: off (reason)`. Numbers have no thousands separator (the
project has no helper for it). The throttle's counters (`PeakInFlight`, `RequestsMade`) are reset by `ScrapeRunState::StartLive` at the start
of each run, because the throttle lives as long as the services of the job.

The report, the Output panel headline and the fill's status line say what was used:

    ScreenScraper: on (account allows 6 threads; at most 4 were busy at once; 120 requests made; 60 requests a minute allowed; 49880 requests left today)

(with ", limited to N here" after the threads when the user capped them; the per-minute and daily parts are left out when there is no such
limit). The numbers are in `ScrapeScreenScraperStatus` (`threadLimit`, `peakInFlight`, `requestsMade`, `workerThreads`).

## When a slot needs a scrape

A normal scrape (Scrape Project, System, Game) works on the slots that need it. A slot needs nothing when it has its own `ScraperGameMedia` whose
file exists **and still fits the configuration**, or when the node is the user's choice. The rule is one class, `SlotConfigMatch`, which the
snapshot builder (which slots to scrape) and `ScrapedSlotResolver` (the mark on a cell) both use.

A node of an unlocked slot with an existing file **fits** when

- its media type is one of the slot's chain types (the slot's own type, or the type of one of its game media fallbacks), and
- its source is allowed by at least one level of the chain that has that media type. `Source` of a level is read as: `ScreenScraperOnly` allows
  ScreenScraper; `LaunchBoxOnly` allows LaunchBox; `Any`, `ScreenScraperFirst` and `LaunchBoxFirst` allow both (`Any` is the project's
  `DefaultSource` first, and that, when it is `Any` too, is `LaunchBoxFirst`); `PixelcadeOnly` allows Pixelcade (and Local). A node with source `Unknown` (imported) is never judged. A node with source `Local` fits only where the chain has a
  `StaticFileFallback`.

**Not compared, on purpose:** the regions (they are a priority order, not a requirement: a game that has only a Japanese image keeps it when the
order changes) and the wished dimensions (ranking by size again is what Re-evaluate Best Matches does; a size tweak must not download everything
again).

A slot that does not fit is scraped like a stale slot and carries the reason ("media type no longer in the chain", "source ScreenScraper no longer
allowed"). The user's own choices are **never** replaced by this rule:

- a `Locked` node (Select, Select and Make Preferred and Use Local Image lock it): counted as locked, as before;
- a node whose storage location is absolute (a file used in place): counted in `slotsOwnFile`, and as satisfied. **Except a node whose source is Pixelcade:**
  its file is used in place too, but it is not the person's choice, so the configuration judges it (it fits or is a mismatch like any scraped image),
  and when its file no longer exists the slot is scraped again (the node is stale and replaced or removed). Locked Pixelcade nodes (accepted by hand)
  are untouched like every locked node;
- a node whose cache record is pinned as preferred for the slot (`preferredForTypes`, also the old tool's flag). The snapshot builder runs before the
  cache is loaded, so the **slot processor** decides: it asks `ScrapeCacheAccess::IsPinned` first and ends the slot as `Kept` ("a record is pinned as the
  preferred image for this slot") without any request. The same three are never cleared (below).

When a slot that does not fit is scraped, a seed in the cache only counts when its source is allowed (a cached ScreenScraper file does not fill a
LaunchBox only slot; a pinned record always counts). If an image is found, the node is replaced in the same undo step as the rest of the scrape
(the applier removes the old node and adds the new one), and the report and the Output panel list it ("Clear Logo: replaced, source ScreenScraper no
longer allowed, now LaunchBox"). If **nothing is found, the slot is cleared** (the user's decision: choosing "LaunchBox only" means exactly that; someone
who wants LaunchBox first with a fall back to ScreenScraper chooses that option): the applier removes the slot's node in the same single undo step as the
rest of the scrape (undo restores it exactly), the outcome is `ScrapeOutcome::Cleared` (appended), and the report and the Output panel say "Clear Logo:
cleared, source ScreenScraper no longer allowed and LaunchBox has no image" (the second half names every source the chain allows). The slot is then missing
like any other: the Media panel cell says "Missing" and the tree shows the badge. **The cache is not touched:** the old record and its file stay, and are
still an alternative that the user can select by hand (which locks the node).

Only a **definitive answer** clears. The rule reuses the stage 6 distinction between "not found" and "failed" (transient errors are never cached):

- Definitive, clears: the source was asked and has no image of the chain's types for the game (LaunchBox: the image index is loaded and has none; ScreenScraper:
  the game answer has none of the types, "game not found" (HTTP 404 text), or ScreenScraper has no id for the system).
- Not definitive, **keeps the old image**: any source the configuration allows that could not be asked: LaunchBox data not downloaded (no image index),
  a failed or refused download (HTTP error, network down), ScreenScraper switched off for the run (quota, bad login, no credentials), a ScreenScraper error
  (server, quota, network). The outcome is `Kept`, the report says "kept: ScreenScraper could not be asked, the old image stays (<what happened>)", and a
  network hiccup never empties slots. `Kept` also remains for the pinned record. A Pixelcade slot whose folder is not set or not there could not be asked, so it keeps its image; "no marquee for this game" is an answer (see
  "Pixelcade").

A node whose file is gone is a different case (a stale node): it keeps its old handling, including removal.

"Nothing to scrape" is shown only when no slot needs work; it names the locked slots and the slots that use the user's own file. Re-evaluate Best
Matches and Fetch Alternatives do not use this rule; a cache fill is not affected. **System media slots** keep the old rule (a node with a file is
satisfied): a system node has no lock and no configuration reference to compare, and LaunchBox has no system images, so there is no clean rule yet.

## Apply

`ScrapeResultApplier::Apply(document, stack, run, undoText)` creates `ScraperSystem` and `ScraperGame` nodes as needed, sets
`CacheName` once, creates the slot's `ScraperGameMedia` (named after the media type, `ConfigRef` = the slot, the fields of the cache
record) or replaces the one whose file was gone, never touches a `Locked` node, creates `ScraperSystemMedia`, sets the learned
`ScreenScraperGameId` when empty, gives a created node the `HasAlternatives` the run worked out (`ScrapeAlternativesPass`, the last step of the engine: the rule of the Media tab icon, `AlternativeSlotCheck`, over the cache, ScreenScraper's stored answers and LaunchBox's index; the applier makes no lookup), and removes stale nodes. If nothing
changes, no undo step is made.

## Report

`ScrapeReport::Text(run, projectName, generated)` is plain text: the counts by outcome, the requests, ScreenScraper's status, the notes and,
per game, the slots that were filled by work, that failed or were not found. Texts of failures are made safe where they are made (no
credential, no un-redacted URL). `ScrapeReport::Write(projectFolder, text)` writes `ScrapeReport.txt` atomically.

Games ScreenScraper marks as not a game (`ScreenScraper.md`, "Not a game") are counted and named in their own section, and the summary line
says how many; with none, neither says anything. A scrape names the games whose ScreenScraper answer it used, fresh or cached: a slot filled
from the media cache or from LaunchBox asks for no answer, so its game is not looked at. The cache fill names every game in its scope that is
marked so, and writes `ScrapeReport.txt` (`ScrapeReport::FillText`) only when there is one, so that a fill with nothing to name leaves the
last scrape's report in place. Scrape Metadata does not report it.

## Cache fill

`ScreenScraperCacheFill(inputs, options).Run(snapshot, cancel, sink)` takes a snapshot built with `Purpose::CacheFill` (games only). For
each included game that has no shard entry (with `refreshOlder`, also entries older than `refreshDays`) it makes one `GameInfo`, on as many
threads as the throttle allows (the account's limits from `UserInfo`). A found game gets a shard entry and its raw answer is kept; a
not-found game is remembered; transient errors are retried and then left for next time; a quota, refused login or closed API stops the run
cleanly. No media is downloaded. The shards are saved periodically and at the end, so a run that is cancelled, stopped or crashed is resumed
simply by running it again. Progress is `done / toFetch`, found, not found, failed, the requests made and what the account has left.

## User interface

`Views/RetroScrapeCommands` (owned by `RetroEditorExtensions`) registers seven commands, none with a default chord. They are in the Collection menu's
"Scrape" submenu, and the first five also appear in the project tree's context menu on the matching object (the project's systems, a system, a game).

| Command | Does | Needs |
|---|---|---|
| Scrape Project | all included games and every system's own images, as the slots say | project with a scrape cache folder |
| Scrape System | the selected system(s): their games and their own images | a selected system or game |
| Scrape Game | the selected game(s), included or not | a selected game |
| Scrape System Images | only the system images, of the selected systems or all | the project |
| Fill ScreenScraper Cache | `ScreenScraperCacheFill` for the project or the selected systems; `refreshOlder` off, `refreshDays` from `ScraperConfig` | the project, developer credentials |
| Download LaunchBox Data | download, unpack and index the LaunchBox dump | the project |
| ScreenScraper Account... | the account dialog | not while a job runs |

All but the last are disabled without a project, without a scrape cache folder, and while any job runs.

**Threading.** `Run` blocks, so each job runs a `GDWorkerTask` (`ScrapeRunTask`, `ScreenScraperCacheFillTask`, the LaunchBox download and index
tasks) on the application's workers; the job (`ScrapeRunJob`, `ScreenScraperCacheFillJob`, `LaunchBoxDownloadJob`, on `RetroRunnerJob`) shows
progress in the modal progress dialog from a mutex-protected `ScrapeProgressState` (the sink only stores numbers). No network request is made
on the main thread: `ScrapeServices::Create` is local (cache folder, stores, names, LaunchBox index) and `ConnectScreenScraper(cancel)` (login
and `ssuserInfos`) is the first step of the worker task.

**Cancel.** A cancelled scrape keeps what it found: the files are already in the cache, so the results received so far are applied as one undo
step and the report says "cancelled". The job ends only when the task is delivered. Cancelling the LaunchBox download leaves the old data
unchanged (the new set replaces it only after the whole download succeeded). Closing the project drops the job and applies nothing.

**Applying.** `ScrapeResultApplier::Apply` runs on the main thread as one `GDTransaction`; the undo text is "{command}: {n} image(s)". The
Output panel gets the headline, the failures first (at most `ScrapeLogText::MaxLoggedFailures`), the notes (at most `MaxLoggedNotes`), the
applied line and the report path; the full report is `ScrapeReport.txt` next to the project file; the status bar gets a one-line summary.
A failure to start (no cache folder, no developer credentials for a cache fill) is a message dialog.

**Injection.** `ScrapeEnvironment` holds the HTTP client, login store, clock, developer credentials and engine options. The real one (WinHTTP,
Windows Credential Manager, the system clock, the built-in developer credentials) is created on first use; tests install fakes through
`RetroScrapeCommands::SetEnvironment`, so no test reads the Credential Manager or contacts a service.

**Account dialog.** `RetroScreenScraperAccountDialog`: user name, a password field (library `GDETextField::SetPasswordMode`: stars, no copy or
cut), buttons Test, Save, Remove (these do not close) and Close. Test runs `ScreenScraperAccountTestTask` on a worker and shows the account's
limits (threads, requests per day and per minute, used today) or the reason. Save stores in the login store and empties the password field;
Remove deletes the stored login. The dialog says whether developer credentials are built in, never their values. The password appears in no log,
Output panel text, recorded UI text or the project.

**Tests.** `App/Tests/ScrapeUiCoreTests.cpp` (services split, tasks, texts) and `App/Tests/Ui/RetroScrapeCommandsTests.cpp` with
`UiScrapeFixture.h` (every flow on a made-up project with fake HTTP; a gated client makes the mid-run cancel deterministic).

## Pixelcade

Pixelcade marquees are a scraper source (stage 8, step 4; plan 5.7). `ScraperConfig.PixelcadeMarqueesPath` is a folder of `<pixelcadeId>-<rom>.jpg`,
`.jpeg` or `.png` (the extension in any case). The code is in `App/Src/Scraper/Pixelcade/`, part of `RetroManagerCore`.

* **Index** (`PixelcadeIndex::Scan(folder, hyphenatedIds)`): the folder is read once per run (only when a slot of the run has a `PixelcadeOnly` level;
  `ScrapeEngine::Execute` does it before the first slot) and not recursively. The system id of a file is what precedes its first hyphen, lower case,
  except for the system-table ids that contain a hyphen (`sega_sg-1000`), which are matched by prefix (the design of `ProjectData.md`, not the old
  tool's first-hyphen split). Names with nothing before or after the hyphen, and other extensions, are ignored. An unset or missing folder is a state
  (`NotSet`, `FolderMissing`), never an empty answer. The folder is the person's own: nothing is written to it.
* **Matcher** (`PixelcadeMatcher::Match(index, pixelcadeId, romFileName, title)`): per file of the system, the score is 1 when its ROM part is exactly the
  game's ROM file name without extension, 0.95 when it equals the ROM name or the title once normalised (`PixelcadeNames::Normalize`: `TitleText` folding,
  brackets removed, other characters one space), else the best `PixelcadeNames::FuzzyScore` (the old tool's `fuzzyScore`, ported with one change, below: the
  thresholds were tuned on it, and `GameTitleMatcher`'s scale jumps from 0 to 0.72) of the normalised ROM name and of the title against the file's
  normalised ROM part. Confident from 0.85 (the exact or the normalised name only), questionable from 0.5 (a name that starts the file name, or is a
  whole-word part of it), below that no match. A name that only starts the file name scored 0.85 and more in the old tool; here it scores 0.70 to 0.84,
  because it is often another game (a sequel or a subtitle) and a confident match is applied without asking. Equal scores go to the shorter file name, then to the alphabetically first. Only files that have every word of
  the entry can score 0.5 or more, so the matcher looks only at the files of the entry's rarest word (a test checks it against a search of every
  file). A system without a Pixelcade id has no match.
* **Engine** (`ScrapeSlotProcessor::ResolvePixelcade`, for a `GameMedia` level whose source is `PixelcadeOnly`, at any level of the chain):
  * confident: outcome `ScrapeOutcome::Pixelcade` (appended), a record with source `Pixelcade`, the **absolute path of the marquee where it is** as storage
    location, its size and pixel size probed; the node gets the media type of that level. Nothing is copied, no cache record is made, no request is
    sent, and the cache lock is the only cache involvement of the run;
  * questionable: **not applied**. A `PixelcadeReviewEntry` (system, game, slot, media type of the level, file, score) goes to
    `ScrapeRunResult::pixelcadeReview`, once per game and slot, and the chain goes on to its fallbacks;
  * no match, or a system without a Pixelcade id (or a Pixelcade level of a system slot, since Pixelcade has no system images): a **definitive** answer,
    like "ScreenScraper has no id for this system": the next fallback is tried, then `NotFound`, and a slot whose old image no longer fits the
    configuration is cleared (`FinishMismatched`);
  * the folder not set or not there: the source **could not be asked** ("Pixelcade: the Pixelcade marquees folder is not set"): `Failed`, or `Kept` for
    a slot whose old image no longer fits (the old image stays); the run notes it once.
  Re-evaluate Best Matches has nothing to rank in a Pixelcade slot (`Unchanged`); a slot filled by a fallback tries Pixelcade again.
* **Stage 7 rules.** A Pixelcade node is judged by `SlotConfigMatch` (`Pixelcade` is allowed by a `PixelcadeOnly` level), not exempt as the person's own
  file, and scraped again when its file no longer exists; a locked node is never touched (all in "When a slot needs a scrape"). The Media tab's cell
  mark (`ScrapedSlotResolver`) judges it the same way.
* **Review** without scraping: `PixelcadeReviewList::Build(document, table, request)` reads the folder once and matches every game whose slot chain
  has a `PixelcadeOnly` level (included games for Project and System scopes; the given games for Games): the result lists the questionable matches in
  system, game and slot order, with counts (looked at, confident, questionable, none, locked). A slot whose node is `Locked` is not listed. Nothing is
  changed. For 5,000 games and 10,000 files see the measurements.
* **Accept** (`PixelcadeAccept::Accept(document, stack, entry)`): the slot's node becomes the candidate file with source `Pixelcade` (absolute path, size
  and pixel size read from the file) and is **locked**, in one undo step "Accept Pixelcade Marquee"; the `ScraperSystem` and `ScraperGame` nodes and the
  game's `CacheName` are made as a selection makes them. It uses `MediaNodeEdit` and `ScrapedNodes`, the layer under `MediaSelection` and `LocalMedia`,
  but writes **no cache record** (a Pixelcade file is in no cache, so no cache lock and nothing outside the project changes). It refuses, changing
  nothing, when the game or slot is gone, the file is gone or not an image, or the node is locked and holds another image.
* **Texts.** The scrape report summary says "Pixelcade marquees: N matched, N to review", the by-type table has a `PC=` column when it is not zero, the
  detail lists `Pixelcade -> <file>` per slot, and a "PIXELCADE MATCHES TO REVIEW" section lists game, slot, file and score. The Output panel headline says
  "N Pixelcade marquees matched, N to review" and lists up to the usual cap of `review:` lines.

## Not here (stage 7)

Fetching alternatives and their counts, re-evaluating best matches, verifying the media cache, repairing cross-game locations, bulk
classify and the exhaustive mode.

## Deviations from the old tool

* ScreenScraper is also switched off for "too many unrecognised requests" (the old tool carried on and kept being refused).
* A cache hit whose file is missing is removed and resolved live (the old tool kept the record).
* Candidate caps (5 per source, 16 for a dimension search) are new.
* LaunchBox peeks and downloads share the one-download gate.
* Pixelcade: a questionable match (0.5 to 0.85) is listed for review and never applied (the old tool applied it and logged a line); a system id with a
  hyphen is matched by its known prefix instead of being split at the first hyphen.

## Measurements

Trial project in memory (246 included snes and nes games), working copy of the cache as the old tool left it, 2026-12-27:

* Typical configuration (logo, screenshot, box front), no network: 224 of the 246 games map to a name the cache holds, nearly all of them only
  through rule 2. 448 logo and screenshot slots of those 224 games were answered by the cache with no request; the whole test, loading the
  project and the cache included, took 1.6 s. The cache holds no box front for these games.
* The project's own configuration (box front with a dimension search, a mix logo), network on, 20 games the cache does not know: 42 slots, 33
  downloaded, 9 copied from files already in the cache, none failed; 72 new records, 41 of them peeked-only; 20 ScreenScraper ids learned. The
  same scope again had nothing left to do. `CacheDump verify` found every file identical afterwards.

Pixelcade review list (`RETRO_PERF=1 RetroManagerTests -tc="Listing the review*"`, `App/Tests/PixelcadeScrapeTests.cpp`): 5,000 games against 10,000 marquee
files of one system (3,000 titles, variants of each; folder scan and matching included), 2026-12-28: 0.066 s in Release, 1.33 s in Debug (most of it
the scan of the folder in Debug).

The account dialog's label adds that the stored login is the entry the old RetroScraper uses, so Save and Remove change it for both programs.

See the task document (`Docs/Tasks/2026-12-27-scraper-core-and-cache.md`) for the figures of the real-data check.

## Videos and manuals

A slot of media type `Video`, `VideoNormalized` or `Manual` is scraped from ScreenScraper only, streamed to a file, limited by `ScraperConfig.MaxVideoOrManualMegabytes`; see `VideosAndManuals.md`.

