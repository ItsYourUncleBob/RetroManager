# Stage 7: scraper views

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 7. Facts about the old code: `Docs/PlanningDocs/SourceSurvey.md` 4.5
(`GameView`, `GameMediaCellWidget`, `AlternativesController`, `GameAlternativesDialog`, `BulkClassifyDialog`, `AddLocalMediaDialog`,
`RetroScraperTreeCustomizer`, and the maintenance functions of `ScraperManager`). Built on stage 6: `Docs/Design/Scraping.md`,
`ScrapeCache.md`, `ScreenScraper.md`, `LaunchBox.md`.

## Goal

See and correct what was scraped. For the selected game, show every configured slot as an image cell (or as missing); look at the other
images the cache and the services have for a slot and choose one, pin it as preferred, or use a local file; go through one slot of all
games of a system page by page (Bulk Classify); see in the project tree which games miss media, by priority; and run the maintenance
commands stage 6 left out.

Exit (plan): pick alternatives and local images for games, bulk-classify a system, badges show what is missing.

## Rules carried over (user, stage 6)

- Interim commits are local; no push until the user asks.
- Credentials are never shown, logged or committed; `*.local.h` stays ignored. Tests use fake services and never the real Windows Credential
  Manager entry.
- Real requests to ScreenScraper and LaunchBox are allowed in development, modest and polite (the account's own limits, small samples, no
  crawling); real-service tests are optional (environment variables).
- The working copy of the scrape cache is `LocalTestData/ScraperCache` (ignored; may be written). The master copy and the user's real
  project are read only for agents.

## Plan

1. **Library: OS file drag and drop.** SDL's drop events reach the widget under the pointer (`OnFilesDropped`, bubbling like other
   events), with a test that feeds the events. Anything else the views need that is general (grid cell signals, a cell drawn from a
   thumbnail and text rows) goes in the library too, with tests there.
2. **Core: what a slot shows** (`App/Src/Scraper/Media/`, `RetroManagerCore`, doctest):
   - `ScrapedSlotResolver`: for a game (or system) and a slot (`ScraperGameMediaConfig`, `MixGameMediaSource`, system media
     configurations): the media node it owns, the file it resolves to (cache-relative or absolute), resolved or missing, and the label
     ("Slot" or "Slot > Actual Type" when a fallback filled it). Orphaned nodes (no owning slot) are listed too.
   - `MissingMediaIndex`: per game the highest priority among its missing slots, bubbled up to the system; kept up to date from document
     changes without rescanning the whole project per change.
   - `AlternativesCollector`: the cache records for every type of a slot's chain (not peeked-only, file exists), plus the record of the
     current file when it is filed under another game or type; one picture once (same URL or CRC). System media likewise.
   - `AlternativeCounts`: whether a slot has alternatives, without the network (`HasAlternatives`, cache count, the ScreenScraper shard,
     the LaunchBox index).
   - `MediaSelection`: applies a chosen cache record to the project as one undo step (creates the node for a missing slot, sets
     `Locked`), and pins it as preferred in the cache (under the cache lock, saved atomically; not an undo step, as in the old tool).
   - `LocalMedia`: a local file referenced in place (absolute storage location, source Local, size read from the file), for an existing
     slot or as a new media node of a type the game does not have yet.
3. **Core: runs** (on the stage 6 engine, cancellable, with progress):
   - **Fetch alternatives**: every candidate of a slot's chain for one game (or a system's media) into the cache only; the project is not
     changed; capped like a dimension search.
   - **Re-evaluate Best Matches**: re-ranks the unlocked, unpinned slots that use a dimension search, and reconsiders slots filled by a
     fallback; a node whose pick stays the best is not touched.
   - **Verify Media Cache**: removes the records whose file is gone (never a file), reports what it removed; says what the project still
     points at.
   - **Update ScreenScraper Cache**: the cache fill of stage 6 with "refresh entries older than n days" switched on.
   - Repair Cross-Game Storage Locations: not ported (see Notes).
4. **UI: Media panel** (a tab beside Games): the selected game's slots as cells in a grid (thumbnail, label, source and region, size,
   "Missing" state, a mark when there are alternatives, a lock mark), system mode for a selected system, thumbnail size, context menu
   (View Alternatives, Use Local Image..., ... and Make Preferred, Add Local Media..., Lock / Unlock, Scrape Game), a file dropped on a
   cell uses it as the local image. **Alternatives dialog**: the cached alternatives at once, new ones appear while the fetch runs;
   Select, Select and Make Preferred, current and preferred marks.
5. **UI: Bulk Classify** dialog: one slot for all games of the selected system(s), paged, thumbnails loaded off the main thread, the same
   context menu and double-click as the Media panel. **Add Local Media** dialog.
6. **UI: tree badges** for missing media by priority (through the existing tree decorator) and the **maintenance commands** in the Scrape
   submenu.
7. **Trial and documents**: a real trial on the working copy of the cache; `Docs/Design/ScraperViews.md`, README, wording for `CLAUDE.md`
   (proposed to the user, not edited by agents).

Not in this stage: mix previews in the Media panel and the mix editor (stage 8); media in export (stage 9); text metadata (stage 10).

## Status

- [x] Task document
- [x] 1 Library: OS file drag and drop (2026-12-27; `GDEWidget::OnFilesDropped`, `OnFileDragEnter` / `OnFileDragLeave`, `GDEFileDropEvent`;
      tests inject drops with `GDEApplication::InjectFileDrop`. Not yet tried with a real drag from Explorer)
- [x] 2 Core: slot resolver, missing index, alternatives collector and counts, selection, local media (`Docs/Design/ScraperViews.md` "Core")
- [x] 3 Core: fetch alternatives, re-evaluate, verify cache, cache refresh (engine runs, `AlternativesFetch`, `ReevaluateBestMatches`, `MediaCacheVerifier`; refresh tests added)
- [x] 4 UI: Media panel and Alternatives dialog (2026-12-27; `Docs/Design/ScraperViews.md` "User interface". The fetch reserves the scrape cache through `RetroScrapeCommands::BeginExternalRun`; `HasAlternatives` is not written; never seen on a real screen)
- [x] 5 UI: Bulk Classify, Add Local Media (2026-12-27; Bulk Classify is modal, 24 cells a page, its Alternatives dialog opens over it; `Docs/Design/ScraperViews.md`)
- [x] 6 UI: tree badges, maintenance commands (2026-12-27; badges are a `GDEProjectTreeDecorator` with an option to turn them off, measured with 4000 games; Re-evaluate, Verify, Update ScreenScraper Cache; no library change)
- [x] 7 Trial and documents (2026-12-27; through the core on the trial project and the working copy of the cache: 392 slots of 196 snes
      games resolved in 0.001 s, 116 alternatives collected in 0.003 s, the index answered in 0.001 s (Release); a capped real fetch of
      alternatives for 3 games made 32 requests and added 29 records; `CacheDump verify` found every file identical afterwards. README and
      `Docs/Design/ScraperViews.md` written. **Nothing of this stage has been seen on a real screen yet: the user's trial is the first.**)
- [x] Exit: pick alternatives and local images for games, bulk-classify a system, badges show what is missing (closed on the user's
      request, 2026-12-27; see Outcome for what the user reported and what nobody has reported)

## Notes / Open questions

- Known limits: no per-cell highlight while a file is dragged over a grid (the whole grid is marked); a fetch
  of alternatives does not write `HasAlternatives` (the mark is computed from the cache); a media node of a system that no slot owns can
  only be looked at; the Verify confirmation reads `MediaCache.dat` on the main thread; a real drag from Explorer and the native file dialog
  have only been driven by injected events; one core test failed once in one run of an implementer and was not seen again (not identified).

- **Repair Cross-Game Storage Locations** repaired project data that a bug of the old tool had left (a media node pointing into another
  game's cache folder). RetroManager's engine copies such a file into the game's own folder when it reuses it, and its projects have never
  had that bug, so there is nothing to repair. **Decided by the user (2026-12-27): not ported.** If old `.scraperproj` projects are imported
  (stage 10) the import handles it.
- **Decided by the user (2026-12-27): a slot whose image no longer fits the configuration is cleared when the allowed sources find
  nothing** (a restrictive source choice such as LaunchBox only is honoured strictly; locked nodes, files used in place and images pinned
  as preferred are still never touched).
- Still unanswered from stage 6 (not blocking): the result of the user's trial through the UI; whether the trial project's scraper
  configuration (box fronts only) was set by hand or should mirror the old slots; the old RetroScraper opening a rewritten cache copy.
- Known gaps left by stage 6 that this stage touches: the UI passes no ROM folder to a scrape; applying a very large result runs on the
  main thread.
- Step 2 and 3 notes: no new data class or property was added. One stage 6 bug was found and fixed on the way (a picture that exists under two
  games was copied again at every fetch; the engine now prefers the game's own record). The decisions are in `Docs/Design/ScraperViews.md`.

### Trial fixes (user's trial of stage 7)

- **A changed slot configuration did not make a filled slot need a scrape** ("nothing to scrape: 4 image(s) are already in the project" after a Clear Logo
  slot was changed to LaunchBox only). A node with a file now has to fit its slot's configuration: its media type in the chain, its source allowed by a
  level of that type (`SlotConfigMatch`, used by the snapshot builder and the resolver). Not compared: regions and wished dimensions. Never replaced: a
  locked node, an absolute file, a record pinned as preferred (decided by the slot processor, which can read the cache). A replacement is one undo step; when
  nothing is found the old image stays (`ScrapeOutcome::Kept`, appended). *(Superseded by the next decision.)* The cache seed only counts when its source is allowed. System slots are unchanged.
  The Media panel and Bulk Classify mark an image that no longer fits. Decisions in `Docs/Design/Scraping.md` ("When a slot needs a scrape") and
  `Docs/Design/ScraperViews.md`.
- **A slot that no longer fits is cleared when nothing allowed is found** (the user's decision: a LaunchBox only logo slot that LaunchBox cannot fill must
  not keep the ScreenScraper logo). The node is removed in the same undo step as the scrape (`ScrapeOutcome::Cleared`, appended; the report says "cleared,
  <reason> and LaunchBox has no image"); the cache keeps the old record and file. Only a definitive answer clears: a source that could not be asked
  (no LaunchBox data, a failed download, ScreenScraper off or erroring) keeps the image (`Kept`, "<source> could not be asked"). Locked, in-place and pinned
  are never touched. Decisions in `Docs/Design/Scraping.md`.
- **The "Clear Logo Source" cell** was a `MixGameMediaSource` (an input of the Marquee mix) whose media type, in the made-up sample, had never been set
  (so it showed a box front). Mix input cells are now labelled "Name (input of Mix)" with a tooltip naming the class; the sample sets the media types its
  names promise (`TestProjectBuilder`: Clear Logo Source is a clear logo, the game "Wheel Fallback" a WheelCarbon, "Box Back Fallback" a box back, the
  system "Wheel Fallback" a system wheel) and `App/Tests/Data/SmallProject` was regenerated (four `MediaType` lines).

## Outcome

Closed on 2026-12-27 at the user's request ("Go ahead and close stage 7 and push please").

Built: the Media tab (the slots of the selected game or system as cells), the Alternatives dialog, Bulk Classify, Add Local Media, the
missing-media badges in the tree, the maintenance commands (Re-evaluate Best Matches, Verify Media Cache, Update ScreenScraper Cache), and
in the library OS file drag and drop. The design is in `Docs/Design/ScraperViews.md` and `Docs/Design/Scraping.md`.

What the user reported from their trial (their own saved project, the working copy of the cache):

- A "Clear Logo Source" cell they did not recognise. It is an input of a mix; it is now labelled as such, and the user accepted the cell
  as correct behaviour.
- A changed slot configuration did not make a filled slot need a scrape. Fixed ("Trial fixes" above).
- After that fix a LaunchBox only logo slot kept its ScreenScraper logo. The user decided that such a slot is emptied when the allowed
  sources have nothing. Done.
- The Alternatives dialog took no mouse input until the application lost and regained focus. The cause was in the library (a modal
  dialog opened during a mouse press left its parent holding the mouse); fixed there with tests.

The user's decisions in this stage: empty the slot when nothing allowed is found; Repair Cross-Game Storage Locations is not ported; the
proposed `CLAUDE.md` wording was applied; the two leftover local stage 6 branches were deleted.

Not reported by anyone:

- The user's re-try of the last two fixes (the dialog input fix and the cleared slot) on a real screen. The dialog fix is checked only
  through the toolkit's own state in headless tests; the operating system's mouse capture does not exist there.
- A real drag of a file from Explorer, and the native file dialog (both driven only by injected events).

The two stage 6 questions that were still open at closing were answered by the user on 2026-12-28: the project's scraper configuration
stays as it is (types the user does not often use make it a better test of ScreenScraper and LaunchBox), and the user does not expect to
use RetroScraper again, so the old program opening a cache that RetroManager changed is no longer a requirement.

Known limits carried forward are in the Notes above.