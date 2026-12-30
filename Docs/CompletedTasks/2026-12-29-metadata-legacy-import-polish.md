# Stage 10: metadata, videos and manuals, legacy import, polish

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 10, sections 5.3 (text metadata precedence), 5.6 and decisions D17, D24, D28. Design
it extends: `Docs/Design/ScreenScraper.md` (the raw answers kept under `ScreenScraperCache/Raw/`), `Docs/Design/LaunchBox.md` ("Where
D28's text metadata will go"), `Docs/Design/Scraping.md`, `Docs/Design/Export.md`.

## Goal

The last large stage before custom systems: the text of a game (description, dates, people, genre, players, rating) comes from
ScreenScraper and LaunchBox as well as from the sources; videos and manuals are scraped and exported; an old BatoceraManager or
RetroScraper project can be imported; and the application gets its help, notices and release build.

## Rules that stand

- Local commits of verified steps; nothing is pushed until the user asks.
- Tests use made-up data, fake services and temporary folders. Real requests to ScreenScraper and LaunchBox only in optional,
  environment-gated checks: few requests, the account's own limits, cached answers, nothing the user does not have.
- Nothing is written to the user's collections, devices, shares or images. A destination is a folder (D25); a trial export goes to the
  trial export folder under `LocalFiles/` only (D26).
- The old RetroScraper does not have to read a cache RetroManager changed (the user, 2026-12-28): the check for it is dropped.

## The stage in four parts, each one the user can try on its own

The stage is large and its parts do not depend on each other, so each part is built, verified and handed to the user before the next.

### Part A: text metadata (first)

First because it is what a device shows for every game, because games from plain ROM folders have no text at all today, and because
most of what it needs is already on disk: the ScreenScraper answers kept by the scrape and the cache-fill job, and LaunchBox's
`Metadata.xml`. It adds no new kind of download.

1. **ScreenScraper text.** Read from the raw answer of a game (`ScreenScraperRawStore`): name, description, rating, release date,
   developer, publisher, genre, players, region, family. Names, descriptions and dates exist per region or language: the project's region
   priority chooses, and a language list chooses the description (see the open questions). A game with no raw answer is asked for once,
   through the same limiter as a scrape.
2. **LaunchBox text.** A new section of the LaunchBox index file (format version 2, built again from `Metadata.xml` without a
   download): overview, release date, developer, publisher, genres, players, community rating, by the game's database id.
3. **Which source, and precedence (D28, plan 5.3).** A `MetadataSource` setting with the values of the image source choice (Any,
   ScreenScraperFirst, LaunchBoxFirst, ScreenScraperOnly, LaunchBoxOnly): a project default in `ScraperConfig`, which a
   `ScraperSystemConfig` can override. With a "first" choice the second source fills only what the first left empty; Any means
   ScreenScraper first. Per field: a value the user typed is never replaced; a scraped value replaces a value from a source game list or
   from identification; `RetroGame.MetadataOrigins` records where each field came from.
4. **Commands.** Scrape Metadata for the project, a system or the selected games (Collection > Scrape and the tree's context menu),
   under the progress dialog, one undo step, a report in the Output panel (fields filled per source, games nothing was found for).
5. **In the export.** Nothing new: the game list already writes these fields from `RetroGame`.
6. Tests, `Docs/Design/Metadata.md`, README; an optional real-data check (counts only).

### Part B: videos and manuals

New media types appended after the existing ones (ScreenScraper `video`, `video-normalized`, `manuel`), downloaded to files in the
cache, slots in the scraper configuration like pictures, published to `media/video/` and `media/manual/` (the folder rule the export already has for a tag) with the `video` and `manual` game list
tags. The Media tab shows the file with "open in the default program"; no playback in the application. Measured for size before the
user scrapes a whole system (videos are large).

### Part C: Import Legacy Project

Read a `.batoceraproj` and a `.scraperproj` (JSON, survey 3.1 and 4.1) into a new project: systems, games with inclusion and ranking,
scraper games matched by ROM path, locked picks and local images; mixes and their configurations; shader configurations reported and
skipped. Built against small made-up project files written from the survey's format notes; the user runs it on the machine that has the
real projects and reports what does not come across.

### Part D: polish

The RetroBat check and `Docs/Design/Destinations.md`, help pages in the Markdown viewer, README
with screenshots made from made-up data, licence notices for the third-party code, a release build script.

## Status

- [x] Task document
- [x] A1 ScreenScraper text from the raw answers (`ScreenScraperTextParser`, `MetadataRegionTable`; asked once via the existing catalog; JSON shapes not yet checked against a live answer)
- [x] A2 LaunchBox text in the index (section 6, `FormatVersion` 2, text loaded lazily; real dump not measured)
- [x] A3 Source choice, precedence, origins, the run and its report (core)
- [x] A4 Commands and UI: origin User on edit (library hook `GDEditCompanions`, `RetroUserEditCompanions`), Forget User Edits, Scrape Project / System / Game Metadata, `MetadataRunJob`, report, tests, README and `Docs/Design/Metadata.md`
- [x] A5 Documents, optional real-data check, the user's trial of part A (the user reported no issue with part A; see Outcome)
- [x] B Videos and manuals (library: `Download` size limit and progress listener, `GDFileOpener`; app: `GameImageMediaType` 45-47, `MediaKinds`, streamed `ScrapeDownloader::FetchFile`, `ScraperConfig.MaxVideoOrManualMegabytes`, Media tab Open in Default Program / Show in Folder, mix and bulk-classify guards, export through the output tag; `Docs/Design/VideosAndManuals.md`. Not run: the real-service trial `RETRO_REAL_SCRAPE_FILES=1` (the `mediaManuelJeu.php` endpoint and the `video` type strings are unverified against the live service); the cache format version is unchanged)
- [x] C Import Legacy Project (core `App/Src/Import/Legacy/`, command and dialog in `Views/`, `Docs/Design/LegacyImport.md`; made-up files in `App/Tests/Data/Legacy/`. Not run on the user's real projects: the format was read from the old tools' code, the first real run is the check)
- [x] D Polish (code and tests done; the README screenshots are not made, they need a window)
  - [x] D1 Write Gamelist To Source: dropped at the user's request, see the plan's D31 (the code was removed again)
  - [x] D2 `Docs/Design/Destinations.md` (the kind is read nowhere in the code; RetroBat statements marked, checklist for a real RetroBat folder; no code change)
  - [x] D3 Help pages `App/Assets/Help/*.md`, `RetroHelpCommands` (Help > RetroManager Help), library `GDEMarkdownDialog`; tests `Ui/RetroHelpTests`
  - [x] D4 `THIRD-PARTY-NOTICES.md` in both repositories, Help > About with version, MIT line and a notices button (library `GDEAboutExtras`)
  - [x] D5 `Tools\Package.ps1` (run once with `-SkipTests`)
- [x] Exit: closed on the user's word (2026-12-30); what was and was not reported is in the Outcome

## Notes / Open questions

Defaults I am building with; each is a setting or a small change if the user wants it otherwise:

- **The game's name.** ScreenScraper's and LaunchBox's names have no region or version tags ("Example Quest", where the source or the DAT
  file says "Example Quest (USA) (Rev 1)"). Default: the name is **not** replaced by a scrape; a project setting turns it on. The name
  is what the top lists matched and what the user sees in the tree, so changing 5,000 of them silently seems wrong as a default.
- **Language of the description.** Default English, then the language of the first region of the region priority that has a text, then
  any. A setting (a list of language codes) changes it.
- **Scraping again.** A later Scrape Metadata replaces earlier scraped values with the current ones, never values the user typed.
- **Rating.** ScreenScraper's is out of 20 and LaunchBox's community rating out of 5; both become the game list's 0 to 1.

### Part A core (A1 to A3): decisions and what A4 must wire

Design: `Docs/Design/Metadata.md`; index file: `Docs/Design/LaunchBox.md`.

- **Origins.** `MetadataOrigin` gained `ScrapedScreenScraper` and `ScrapedLaunchBox` (appended). `IdentifyPlanner` protects them like `Scraped`.
- **Settings.** `ScraperConfig`: `MetadataSource` (default `Any` = ScreenScraperFirst), `ScrapeGameNames` (false), `MetadataLanguages`;
  `ScraperSystemConfig.MetadataSource` (`Any` = use the project's). No existing project file needed re-saving.
- **Name.** Only with `ScrapeGameNames`, never over a User name; the applier fixes `ScraperGame.CacheName` first (the cache is keyed by it).
- **Origin User on edit (done in A4).** The library's `GDEditCompanions` (registered on the command stack, asked by `GDESelectionBinder` for the
  property panel and the Table panel) lets `RetroUserEditCompanions` set the origin in the edit's own undo step; see `Docs/Design/Metadata.md`.
- **Catalog tweak.** `ScreenScraperGameCatalog::Get` with `ignoreShard` replaces a memoized shard-only answer so a game whose shard hit has no raw
  answer is asked once.
- **Entry points for A4.** `MetadataSnapshotBuilder::Build(document, ScrapeScopeRequest, systemTable, cacheNames*)` on the main thread;
  `ScrapeServices::Create` as the scrape job does; `MetadataRunTask` (GDWorkerTask; takes services, snapshot, options, a `MetadataProgress` and a cancel
  flag); `MetadataApplier::Apply(document, stack, run, undoText)` on the main thread (one undo step); `MetadataReportText::Format/Summary`.
- **Progress counters.** `MetadataRunCounts` (games, done, found, notFound, allUser, skipped, requests, storedAnswersRead, failed, fieldsPlanned,
  screenScraperNotFound), read through `MetadataProgress::Get()`.
- **Report fields.** `MetadataReport`: games looked at, changed, unchanged, gone, all-user, not-found names (first N), fields filled in total / per
  source / per field, names changed, requests, failures (safe texts), cancelled.
- **Not verified:** real ScreenScraper answers and the real LaunchBox dump (build time, file size, peak memory).

### A4 notes

- The three commands are labelled "Scrape Project Metadata", "Scrape System Metadata" and "Scrape Game Metadata" (the menu has no room for three entries
  that read the same); the report and the undo step say "Scrape Metadata". "Selected systems": like the image scrape, the system command takes the first
  selected system (or the system of the selected game).
- A cancelled run applies what it found (as the image scrape does) and says so.
- The Games panel (`RetroGamesTablePanel`) does not edit text; the cell edits that make a field the user's are those of the library's Table panel and the
  property panel.
- The progress line has no live thread numbers: `MetadataProgress` keeps ScreenScraper's status as it was at the start and the request count of the run.

### Real-data checks (2026-12-29)

- **Text parser on stored real answers** (`RealMetadataTests`, read only): 25 answers, all parsed; name, description, rating, release date, developer,
  publisher, genre and players in 25, family in 23; no markup left, no malformed date or rating.
- **Videos and manuals against the real service** (`RealScrapeTests` with `RETRO_REAL_SCRAPE_FILES=1`, one game, a scratch cache folder): 3 requests
  (1 game info, 2 downloads) in 8.7 s; one video of 5.0 MB (`.mp4`) and one manual of 7.9 MB (`.pdf`) streamed to the scratch folder and accepted by
  the leading-bytes check; the second run had nothing to do and made no request. The manual endpoint (`mediaManuelJeu.php`) works as built.
- **Not checked:** a file over the size limit against the real service; the normalised video type; the real LaunchBox dump.

### Part C: decisions and what the first real run should check

Design and mapping: `Docs/Design/LegacyImport.md`.

- **Old code over survey.** The old tools wrote no destination into the project; the two output folders (`OutputGameLocationRoot`, `TargetRomsPath`) become destinations. `UseForShare` is the new `UseForBios`; `UseForBoot` is skipped. `ImageCacheRoot` is `ScrapeCacheRoot` as written.
- **Matching.** Scraper games match games by ROM path inside the system (exact after backslash and leading `./` normalisation; a difference of letter case only is a second, counted rule). The first of two games with one ROM path is the match.
- **Atomic.** The project is written to a hidden `.<folder>.importing` folder and renamed; cancel or failure removes it.
- **Not decided by old code, check on a real run:** the real project's `BatoceraGame` property set (read from the class, not from a file), the form of ids in real files (hex and decimal are both read), whether the real `RomPath` of a scraper game equals the game's (the report counts the ones that do not match), and that every enum name in a real file is read (an unreadable one is counted).

### Part D: decisions and open points

- **Destinations.** `DestinationKind` is stored and copied into the export snapshot and read nowhere else: all five kinds write the same layout. RetroBat was not checked on an install; the checklist is in `Docs/Design/Destinations.md`.
- **Help.** Menu paths in the pages are written `**Menu > Entry**`; `Ui/RetroHelpTests` walks the real menus and refuses a path that is not an entry. The pages are found from the application asset folder (`App/Assets/Help`), also in a package.
- **Notices.** Open points (Material Symbols copyright line, SDL3's own bundled third-party files, HarfBuzz `ms-use`) are listed in the notices.
- **Package.** The packaged program searches upwards from its folder for `Assets` and `App/Assets` as it does in the tree; the Release program has the build-time source path compiled in (used first when it exists, so on the development machine a package run uses the source tree's assets).

### Write Gamelist To Source: dropped (D31, 2026-12-29)

- The command was built as part D1 (`81c3c20`) and removed again (`eeac991`) at the user's request: a source is a read-only input whose
  `gamelist.xml` stays minimal, because one 1g1r-style collection is to feed many projects and destinations. The decision is D31 of the plan.
- **Deferred, not part of this stage:** writing identification results (a game found by hash at ScreenScraper) back into a source's game
  list, and how the 1g1r collection should be marked up for RetroManager. That is a separate design task; it starts when the user makes the
  collection available, and its task document is created then.

## Trial fixes (2026-12-30)

Reported by the user while trying the program:

1. "Open in Default Program" and "Show in Folder" were greyed out for scraped videos and manuals, and absent for pictures. **Cause:**
   `RetroMediaPanel::SetFileOpener` was only called by tests (which install a fake), so `m_opener` was null in the real program. **Changed:**
   `RetroEditorExtensions` makes the opener (`GDWindowsFileOpener`, replaceable by `SetFileOpenerFactory`) and gives it to the Media panel; both
   commands are on every cell (enabled when the file exists, disabled for a mix cell and an empty slot); the UI tests' `main()` installs a fake
   factory so no test can start a program, and a test checks the real start-up path (`RetroStartup::OnEditorCreated`, now also compiled into
   `RetroManagerUiTests`) installs a `GDWindowsFileOpener` without calling it.
2. The alternatives icon showed on video and manual cells with nothing else to choose, and the node's `HasAlternatives` read false. **Cause:**
   `AlternativeCounts::ForGameSlot` said true for any ScreenScraper medium of the type, including the one shown. **Changed:** one rule,
   `AlternativeCandidates` (a picture other than the shown one, counted once), used by the icon, Bulk Classify and `ScrapeResultApplier`; the node's flag
   is no longer a reason for the icon. Docs: `ScraperViews.md`, `VideosAndManuals.md`, `Scraping.md`, the help page.


### Second round (2026-12-30): read-only properties and the stored `HasAlternatives`

The user found `HasAlternatives` editable in the property panel and asked for an audit of read-only properties.

- **Library (`GenericDataEditor`, commit `3baa32f`, its task `2026-12-30-read-only-binder-guard.md`).** `ReadOnly` stays a rule of the user interface only, but the
  selection binder's write functions and the row's reset button now refuse a read-only property themselves (a warning in the log); code is not held back.
- **Tagged read-only (`GD_ATTR_READONLY`):** `ScraperMedia` (both derived classes): `SourceUrl`, `Crc`, `Region`, `FileSize`, `Source`; `ScraperGameMedia`: `MediaType`,
  `HasAlternatives` (`ConfigRef` already was); `ScraperSystemMedia.MediaType`; `ScraperGame.Game`; `ScraperSystem.System`. **Not tagged, the user decides:** `Locked`,
  `StorageLocation`, `ScreenScraperGameId`, the game's `ScreenScraperId`, `GameId`, `GenreId`, `RomPath`, the media path fields, `OurRanking`, `RetroSystem.System`. No
  flow of the program edits a tagged property through the property panel or table; every writer is code. Pinned by `App/Tests/RetroReadOnlyTests.cpp`.
- **Stored `HasAlternatives`** now follows the rule of the Media tab icon (`AlternativeSlotCheck`), worked out by the scrape run on its own thread
  (`ScrapeAlternativesPass`) and handed to `ScrapeResultApplier` in the result; the applier does no lookup. Design: `ScraperViews.md`. Tests:
  `ScrapeStoredAlternativesTests.cpp`, `Ui/RetroReadOnlyRowsTests.cpp`. The tooltip says "as of the last scrape of this slot".
- **Left as it is:** nodes of slots a scrape does not touch (locked, local image, Pixelcade) and nodes from before this rule keep their old value until the slot is scraped again.
- **Measured:** `AlternativesCostTests.cpp` (Debug build): about 98 microseconds per cell over 5,000 games x 6 slots (30,000 cells, 2.9 s) with a cache of two pictures and
  three ScreenScraper medias per slot; Release is several times faster.


### Third round (2026-12-30)

User decisions on the open questions of the second round:

- **Borderline properties stay editable**, except the scraped media's `StorageLocation`, which is now `GD_ATTR_READONLY` (declared in `ScraperMedia`; the
  pinned set in `RetroReadOnlyTests.cpp` and the row test in `Ui/RetroReadOnlyRowsTests.cpp` follow). Everything else in the audit is unchanged.
- **Scraped nodes cannot be renamed by the user** (scraped system, scraped game, their media): done with the library's `GD_NAME_READ_ONLY` on
  `ScraperSystem`, `ScraperGame`, `ScraperGameMedia` and `ScraperSystemMedia`. The library's lock was first enforced by the model (`GDObject::CanRename`),
  which would have stopped the program's own renames; it was made a rule of the user interface only, like `ReadOnly` (library task
  `2026-12-30-name-lock-ui-only.md`). The lock is not inherited, so `ScraperMedia` (abstract) carries none. Tests: `RetroNameLockTests.cpp` (the pinned set and
  a code rename), `Ui/RetroNameLockTests.cpp` (the tree refuses all four kinds, a game still renames).
- **Asset folders beside the executable are preferred** (user decision 2026-12-30): the program looks for `Assets` and `App/Assets` from its own folder upwards
  first and uses the compiled-in source-tree path only as the fallback, so a package never reads the developer's source tree. Done in the library's
  `GDEAssetsLocator` (task `2026-12-30-asset-locator-prefers-exe.md`); `Main.cpp` and `RetroStartup` go through it, so `RETRO_ASSETS_DIR` is the fallback too.
  `Tools/Package.ps1` now fails when the package lacks `Assets\Fonts`, `App\Assets\Data\Systems.json` or `App\Assets\Help`. Test: `Ui/RetroAssetLocatorTests.cpp`.
- **Developer credentials (D32, user decision 2026-12-30)**: the mechanism stays as built. The ScreenScraper developer id and password are compiled in
  from the git-ignored header and are never in the repository; the owner builds their own into programs they release, and anyone building their own version
  supplies their own (README, "ScreenScraper also needs developer credentials"). Reading them at run time was not chosen. The `Package.ps1` warning was reworded.
- The other open questions: the part A defaults stay as built; the absolute paths in the planning documents stay; the licence gaps wait for the user's audit
  before a public release; the library's documents no longer name the application.

## Outcome

Closed 2026-12-30 on the user's word: "I'm ready for a close and push. Everything is looking good."

What the user reported from their trial (the Release program, a small real project, the working copy of the scrape cache):

- "It's looking really good", with these issues, all fixed and tried again by them before closing ("That's all looking good"):
  - Open in Default Program and Show in Folder were greyed out on a scraped video and manual; they wanted both on pictures as well.
  - The alternatives icon showed on video and manual cells that had no alternatives.
  - The stored `HasAlternatives` of a scraped medium disagreed with the icon, and could be edited; they asked for read-only markup that affects
    only the user interface and an audit of all properties.

Decisions the user made during the stage:

- **D31**: sources are read-only inputs; Write Gamelist To Source was built and removed. Writing identification results back to a source, and how
  a 1g1r collection is managed as the source of every project, is a separate design task that starts when the user makes that collection
  available. Not started.
- **Read-only**: the audit's borderline properties stay editable except the scraped media's `StorageLocation`. Scraped nodes cannot be renamed
  by the user (the library's name lock, made a rule of the user interface only).
- **D32**: the developer credentials stay compiled in from the git-ignored header and are never in the repository.
- The program prefers the asset folders beside its executable; the compiled-in path is the fallback.
- The part A defaults stay as built (names not replaced by default, the description's language order, a re-scrape never replaces what the user
  typed). The absolute paths in the planning documents stay. The licence gaps wait for the user's own audit before any public release.

Not reported by the user, so not claimed here:

- Scrape Metadata against the live services on real data (agents never ran it live either; the parser was checked against 25 stored answers).
- Import Legacy Project on the real old projects, which are on another machine. The format was read from the old tool's code and made-up files.
- The help pages, the About window and the licence notices, and the RetroBat checklist of `Docs/Design/Destinations.md`.
- The third round (name lock, `StorageLocation` read-only, the asset folder preference): made after the user's last trial, verified by tests only.
- A file over the size limit and a normalised video against the real service.

Verification of the final state (2026-12-30): library Debug tests 14 of 14 and Release build; application Debug tests 4 of 4, the recorded main
window unchanged, Release build, Release tests 927 of 927. `Tools\Package.ps1 -SkipTests` assembled a package of 207 files; no packaged program
was started.

Left alone: the README screenshots; the file commands in the Alternatives dialog, the image browser and the Mix tab; the alternatives icon does not
know that ScreenScraper is switched off for a session; a stored `HasAlternatives` is as old as the slot's last scrape; Scrape System Metadata takes
one system; a rename in the tree does not mark the name as the user's.
