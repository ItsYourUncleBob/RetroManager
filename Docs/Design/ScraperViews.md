# Scraper views

Design of stage 7 (see `Docs/CompletedTasks/2026-12-27-scraper-views.md`). Built on `Scraping.md` and `ScrapeCache.md`.

## Core (no UI)

Everything here is in `RetroManagerCore`, folder `App/Src/Scraper/Media/` (the runs also touch `App/Src/Scraper/Scrape/`). Tests:
`App/Tests/ScraperMediaTests.cpp`, `ScraperMediaRunTests.cpp`; an optional trial on real data: `RealMediaTests.cpp`.

### What a slot shows

`ScrapedSlotResolver` (main thread) turns a game or a system into `ResolvedSlots`: one `ResolvedSlot` per slot that applies (slots come from
`ScrapeSlotCatalog`, which the snapshot builder uses too, so both always agree), plus the orphaned nodes.

- A slot owns the node whose `ConfigRef` is the slot's configuration id; the media type is never used to find a node (two slots of one
  type each have their own). A system slot (no config reference) is matched by its media type.
- Resolved = a node whose file exists (cache-relative or absolute path, the stage 6 path code), else the slot's own system-image or
  static-file fallback when that gives a file.
- Label: the slot name; "Slot > Actual Type" when a fallback of another type filled it; "Static Image" for a static file; " [Config name]"
  is added only when two applicable configurations would show the same label. Source text: "ScreenScraper (US)", "LaunchBox".
- A mix input (a `MixGameMediaSource` or `MixSystemMediaSource` a mix needs) explains itself: "Clear Logo Source (input of Marquee Mix)", the first
  mix that uses it, then " +n" when others do too ("... (input of Marquee Mix +2)"), "(not used by a mix)" for a source no mix layer refers to
  (`ScrapeSlotCatalog` lists the names of all mixes that use a source). The "> Actual Type" suffix comes first, the mix text last. The cell's tooltip names the
  real class: "Clear Logo Source is a MixGameMediaSource: an input of Marquee Mix."
- **Does not match the configuration.** A slot with an unlocked node, a file in the cache (not an absolute one) and a node that no longer fits the slot
  (`SlotConfigMatch`, see `Scraping.md`) gets `ResolvedSlot::fitsConfig == false` and the reason. It still counts as having an image (it is not missing, and
  `MissingMediaIndex` ignores the flag); a scrape replaces it, or clears it (the cell becomes "Missing") when the sources the slot allows have no image
  (`Scraping.md`). A record pinned in the cache is not known here (the scrape keeps such an image), so the mark can
  show for an image a scrape will keep.
- Type names are shown with spaces before capitals (`MediaTypeNames`); real class names are never replaced.
- Orphans: nodes with no config reference, or a reference to no applicable slot (for a system: a type no slot has).
- `MediaFileCheck` caches the file checks (thread safe).

`MissingMediaIndex`: per game, the highest `Priority` among the configured slots that resolve to no file; per system, the worst of its
effectively included games. Mix sources and generated images do not count; excluded games do not count.

- A node whose file is gone **counts as missing**. Files are looked at once and remembered until `Rebuild()`; changes made through the
  document (scrape, selection, undo, lock) are seen at once.
- The index listens to the document and forgets only what a change can affect (a game's node, a system's nodes, the configuration, the
  cache root); values are recomputed lazily, so nothing is rescanned per change. `Changed` is emitted after the change is complete: from the
  command stack's `Changed` when a stack is given (also for undo and redo), otherwise after a property change or add; a removal alone needs
  the stack or `NotifyIfChanged()` (the object is still in the tree during `ObjectRemoving`). `Invalidate(game)`, `Invalidate(system)`,
  `Rebuild()` are the explicit API.

### Choosing

`AlternativesCollector` (read only, never prunes the store): the cache records of the game's cache name whose type is in the slot's
chain, without peeked-only records and records whose file is missing; when the current node's file is not among them, the record with that
storage location (any game or type) is put first; one picture once (same URL or CRC; the current one wins); marks current and preferred.
System slots likewise by system type.

`AlternativeCounts` (the icon of a cell, the Bulk Classify filter): **the slot has alternatives when at least one picture other than the one it shows
can be offered** (`AlternativeCandidates`). The candidates are the cache's records of the chain types (not peeked-only, not the shown picture's own record),
the ScreenScraper shard's media of those types and LaunchBox's candidates, each source only for a type whose source setting asks it
(`ScrapeSourceOrder::ForDimensionSearch`), a picture counted once (same URL or CRC, as `AlternativesCollector::SamePicture`). The shown picture is the
node's when its file exists (a local image, a fallback's picture or nothing shown excludes nothing). So: one ScreenScraper video or manual, the one
shown, has no icon; the shown one plus any other has; a slot filled from LaunchBox while ScreenScraper has one picture has; an empty slot with one
candidate has (the dialog would list it); a slot showing a local image has when a source offers anything. The node's `HasAlternatives` is **not** a
reason: it is written by a scrape and can be stale (an older rule, a legacy import, a cache that changed since), so the grid never reads it. No network,
no writes, one result per cell.

**The stored `HasAlternatives` is the same rule, as of the last scrape of the slot.** The rule is one class, `AlternativeSlotCheck::Evaluate`, over a plain
`AlternativeSlotQuery` (the game's names, the shown picture, the chain's media types each with its effective source: the slot's own setting, an `Any` replaced
by the project's default source as the scrape does) and an `AlternativeSourceReader` for the thread it runs on. The icon uses `StoreAlternativeReader` (the
stores, main thread); a scrape uses `RunAlternativeReader` (`ScrapeCacheAccess` under its mutex, and LaunchBox's immutable index) from
`ScrapeAlternativesPass`, the last step of `ScrapeEngine::Run` and `RunReevaluate`, on the run's own thread **after every slot is done** (so the answer a later
slot of the game fetched counts, as it does for the icon). It puts `alternativesKnown` / `hasAlternatives` into each result that makes a node
(`Downloaded`, `FromCache`, `Seeded`, not a local file or a Pixelcade match); `ScrapeResultApplier` gives the created node that value and does no lookup,
reads no store and adds no command for it. A node the applier does not touch (locked, a local image, a Pixelcade match), one from before this rule and one
from a legacy import keep what they have until the slot is scraped again; a second scrape that finds nothing to do changes nothing and makes no undo step.
The property's tooltip says so ("as of the last scrape of this slot"). Cost of the check: see "Measured cost" below.

`MediaSelection`: one undo step (a `GDTransaction`) writes the record into the slot's node (created for a missing slot, typed with the
record's own type, config ref set), `Locked` true, and the ScraperSystem / ScraperGame nodes if missing. A record filed under another game is
copied into this game's folder with a record of its own (as the engine does); an absolute (in place) record is not copied. The cache side
(the copy, "make preferred") runs under the cache lock through `MediaCacheSession`, is saved atomically and is **not part of undo** (the
cache is shared; a pin stays when the selection is undone). `MakePreferred` works on the disk file: callers reload their in-memory store.
`SetLocked` is an undo step.

`LocalMedia`: a local image is referenced in place (absolute storage location, source Local, no URL/CRC/region; size, width and height read
from the file) and applied like a selection. Rejected: a missing file, a non-image, a file inside the cache's `LaunchBox` or
`ScreenScraperCache` folder. "Add local media" lists the types the game (or system) has no node for; the node is attached to a slot only when
exactly one configured slot (never a mix source) has the type in its chain and has no node yet, otherwise it is left orphaned.

### Runs

All runs block (a pool task or test), take the cache lock, can be cancelled, report through the progress sink and never change the project.

- **Fetch alternatives** (`ScrapeEngine::RunAlternatives`, snapshot purpose `Alternatives`, `AlternativesFetch`): every candidate of the
  slot's chain types into the cache only, at most `maxAlternativesPerTypeAndSource` (default 16) candidates examined per type and source;
  what the cache has is skipped; each new record goes to `OnAlternativeAdded` as it arrives and into `ScrapeRunResult::alternatives`.
  Throttle and switch-off rules are the engine's. The result tells the caller whether the slot now has more than one picture.
- **Re-evaluate Best Matches** (`RunReevaluate`, purpose `Reevaluate`, `ReevaluateBestMatches::Apply`): only unlocked slots with their own
  node whose file exists and which use a dimension search or were filled by a fallback (node type differs from the slot's, or source
  Local). Pinned dimension-only slots are skipped. Candidates of unknown size rank last (no peeking). A pick that stays the best is
  `Unchanged` (the applier ignores it: no command, no undo noise). Replacements go through the existing applier in one undo step
  "Re-evaluate Best Matches". Mix sources are included (the old tool covered only configured slots).
- **Verify Media Cache** (`MediaCacheVerifier::Verify`): under the lock, removes records whose file is missing, never a file. Kept:
  peeked-only records, records with an absolute location (the file is the person's own and may be offline; counted), records of a platform
  the table does not know. A cancel saves **nothing** (removal happens after the walk). `FindNodesWithMissingFiles` (main thread) lists the
  project nodes that point at a missing file.
- **Update ScreenScraper Cache**: `ScreenScraperCacheFill` with `refreshOlder` re-asks entries older than `refreshDays`; a failed refresh
  keeps the old entry; a definitive "not found" on refresh replaces it. Tests added; no new class.
- Repair Cross-Game Storage Locations is not ported.

### Stage 6 changes

The slot enumeration moved to `ScrapeSlotCatalog`; the node lookups to `ScrapedNodes`; `ScrapeRunTask` takes a `Kind`. Fixed: a picture
that exists under two games was copied again at every run (the engine now prefers the game's own record, `FindOwnHit`).

## User interface

Stage 7, step 4. Code: `App/Src/Views/RetroMediaPanel` (and its model, painter and helpers), `RetroAlternativesDialog` (with its run, model and
grid), `RetroViewSettings`; the logic that needs no window is in `App/Src/Scraper/Media/` (`MediaCell`, `MediaCellBuilder`, `MediaAvailability`).
Tests: `App/Tests/MediaCellTests.cpp`, `App/Tests/Ui/RetroMediaPanelTests.cpp`, `RetroAlternativesDialogTests.cpp`, the fixture `UiMediaFixture.h`.
Mix previews ("Generated" cells) are not part of this step (stage 8).

### The Media panel

A fixed tab named "Media" beside "Games" (icon `mix_image`, `RetroEditorExtensions::MediaPanel()`).

- **What it shows.** A `RetroGame`, or a scraped node of it (`ScraperGame`, `ScraperGameMedia`): the game, one cell per slot from
  `ScrapedSlotResolver::ResolveGame` (configured slots, mix sources, then orphaned nodes). A `RetroSystem`, or a node of its scraped system: the system's
  own media slots the same way. Anything else selected: the panel keeps what it shows (as the Games panel does). Nothing selected: an explanation. No project,
  no system table, or no slots for the game's system: an explanation too (the grid is hidden then).
- **A cell** (`MediaCell`, made by `MediaCellBuilder`): the thumbnail, or "No Image" in its place; the label ("Box", "Box > Clear Logo" when a fallback
  filled it); the source and region, or "Missing" in the warning colour; for a missing configured slot "Priority: High"; for a resolved one its pixel size;
  a lock mark; a mark when the slot has alternatives. The cell holds ids, not pointers.
- **The mismatch mark.** A cell whose image no longer fits the configuration (`MediaCell::fitsConfig`) draws a warning icon (theme token `@Warning`) in the
  top left corner of the picture, in the Media panel and in Bulk Classify. The tooltip (`RetroMediaGridView`, `RetroBulkClassifyGridView`, through
  `RetroMediaToolTipSource` on the model): "Does not match the configuration: source ScreenScraper no longer allowed. Scrape to replace or clear it."; a mix input's tooltip
  also says what it is.
- **Costly things are asked for painted cells only** and remembered until the next refresh: the pixel size (the file's header), and the alternatives mark
  (`MediaAvailability` over `AlternativeCounts`: the media cache read once from disk, the ScreenScraper shards, the LaunchBox index when its data is in the
  cache; no network, no lock, nothing written). Thumbnails come from a `GDEThumbnailCache` of the panel (up to 320 px), which decodes on the workers; the
  grid repaints when one is ready.
- **Staying current, without polling.** The panel listens to: the editor's selection; the command stack's `Changed` (a scrape applied, a selection, a
  local image, lock, undo, redo, an edit of the scraper configuration: all of them go through the stack); the document manager (opened / closing: the
  cells point into the project, so they are dropped when it closes); and `RetroScrapeCommands::CacheChanged` (a scrape, cache fill, LaunchBox download or
  outside run ended: the cache counts are read again). Every one rebuilds the cells of the shown game (one `ResolveGame`); the selected cell stays selected.
- **Selecting a cell** selects its node (the slot's own node, the system image that fills it, or the orphan) in the editor, so the property panel shows it;
  the panel then ignores that selection change and stays on the game.
- **The thumbnail size** is a slider in the header (96 to 320, step 16), kept in the user settings (section "RetroManager", key `mediaCellWidth`; the other
  keys of the section are kept: `RetroViewSettings`).

### Actions

Context menu (right click, the Menu key) and Return or double click for the first entry:

| Entry | Enabled when |
|---|---|
| View Alternatives... (Return, double click) | a project is open and no Alternatives dialog is open; not for a system image no slot owns |
| Use Local Image... / Use Local Image and Make Preferred... | as above, and nothing runs (`RetroScrapeCommands::IsBusy`) |
| Open in Default Program / Show in Folder | the cell shows a file that exists (a picture, video or manual: a scraped, local, Pixelcade or system-image cell); an empty slot and a mix cell (composed in memory, no file) show both disabled; the menu has no place for a reason |
| Lock / Unlock | the cell has a game node of its own, in the other state, and nothing runs |
| Scrape Game | a game is shown and the stage 6 command may run (`RetroScrapeCommands::ScrapeGameOf`, the command's own job) |

"Add Local Media..." (step 5) goes after the two Use Local Image entries (a comment in `RetroMediaPanel::BuildMenuFor` marks the place; `TagAddLocalMedia` is
reserved).

- Use Local Image opens the platform's file dialog (images first, then all files) and goes on through `LocalMedia`; the code path under it is
  `UseLocalImageFile(item, path, makePreferred)`, which tests call (and the dialog's answer is injected with `GDEFileDialog::DeliverForTest`).
- **A drop on a cell** (`OnFilesDropped`, the library's OS file drop): the first dropped file with an image extension, else the first file (so that the error
  says what is wrong), is that slot's local image, the same path as Use Local Image. A drop on anything but a cell does nothing (not handled). While files
  are dragged over the panel the grid gets the focus ring (the library tells the widget, not the position, so there is no highlight of the single cell).
- Lock and Unlock are `MediaSelection::SetLocked`. Every change is one undo step.
- **Errors** (a file that is missing, not an image, inside the cache; a cache that is in use) are logged (`Log::Error`, so they are in the Output panel), shown in
  the status bar, and in a message dialog.

### The Alternatives dialog

`RetroAlternativesDialog(editor, scrapeCommands, RetroAlternativesTarget)`: for a game slot (also one with no image), a system slot, or a node no slot owns.

- At once: `AlternativesCollector` over a fresh read of `MediaCache.dat`, as a grid of cells: thumbnail, source and region, the type when the slot's chain has
  several, the pixel size, "Current" and "Preferred" marks.
- **The background fetch.** `Open()` starts it unless something else works on the scrape cache: `ScrapeServices::Create` (local only: stores, cache names,
  LaunchBox index) and `AlternativesFetch::MakeSnapshot*` on the main thread, then a `ScrapeRunTask` of the alternatives kind on the application's workers
  (`RetroAlternativesRun`); `ConnectScreenScraper` and every request are on the worker. The sink the engine reports to is posted to the main queue
  (a mailbox that the run empties; an arrival after the dialog is gone is dropped), so the new records appear in the grid in the order they come. A node no
  slot owns is not searched (it has no chain); the dialog says so.
- **Status line:** "Searching... (n found so far) | ScreenScraper: ..." while it runs, then "n alternatives" (or "No alternatives found") and the notes of
  the run (why a source was not used: ScreenScraper off, LaunchBox missing ...; the first two, all of them in the Output). "Stopping the search..." after a
  close or a choice.
- **Gating.** The progress dialog is not used (the dialog is the progress), so the fetch is not a `RetroJobController` job. Instead it takes a reservation on
  the scrape side: `RetroScrapeCommands::BeginExternalRun()` puts the commands in a new stage, `External`, in which `IsBusy()` is true and every command (and
  the account dialog) is disabled; it fails when a command or job is running, and then the dialog shows the cached pictures only and says "A job is running".
  The reservation is given back (`EndExternalRun`, which emits `CacheChanged`) when the task has been delivered, not when the dialog closes, because the
  cache lock is held until then. Chosen because it is the one place that already decides "may something start on the cache" for every command, with nothing
  new for the job controller (whose jobs are the modal, project-changing ones); the other jobs (import, hash, export) cannot run at the same time as the
  dialog because it is modal and the Media panel's actions check `IsBusy`.
- **Choosing.** Select (double click, Return, button, menu) and Select and Make Preferred (Shift + double click, Shift + Return, button, menu) call
  `MediaSelection::SelectForGameSlot` / `SelectForSystemSlot` / `SelectForGameNode`: one undo step, the pin saved in `MediaCache.dat` (not part of undo); the
  dialog closes and the panel (listening to the stack) updates. A choice while the search runs stops the search first (the cache lock is held by it) and is
  applied when it has stopped; a failure (cache in use ...) is logged, shown in a message dialog and the status line, and the dialog stays open.
- **Closing** (button, Escape, title bar) cancels a running search and closes when the task has been delivered, so the cache is free when the dialog is
  gone; the project is not changed. When the project closes under it, it closes too.
- **`HasAlternatives` of the node is not written.** A fetch changes nothing in the project by design, and writing a flag would be an undo step nobody asked for
  (or would be a change outside undo). The mark of a cell does not depend on the flag: `AlternativeCounts` counts the pictures in the cache, which a fetch has
  filled, so the mark is right after it (a test checks it). The flag stays what a scrape sets (`AlternativesFetch::Summarize`'s `hasAlternatives` is only
  the dialog's own summary of the cache).

### Bulk Classify

Stage 7, step 5. Code: `Views/RetroBulkClassifyDialog` (with `RetroBulkClassifyModel`, `RetroBulkClassifyGridView`); the logic without a window is
`Scraper/Media/BulkClassifyList` (`GamesFor`, `SlotsFor`, `Filter`, `CellFor`). Command "Bulk Classify..." in the Scrape submenu (after Download LaunchBox
Data) and in the context menu of a system. It is enabled with a project that has a scrape cache folder, a selected system or game, no job running and no
other Bulk Classify dialog open.

- **One slot for many games**: the selected systems' effectively included games, plus the selected games as they are (an excluded game too), each once,
  in project order. The slot chooser lists the configured slots (not mix sources); the filter chooser: All, Missing, Has Alternatives, Not Locked.
  Changing either starts on the first page.
- **Pages of 24**, "Page n of m, k games", Prev / Next buttons and PageUp / PageDown in the grid. Only the 24 games of the page are resolved in full
  (the filters use cheaper checks, a full resolve only for Has Alternatives); thumbnails are asked for only when a cell is painted. The games are kept as
  ids, so the list survives a change.
- **A cell** is the Media panel's (same marks, same painter), with the game name as the label and "> Type" for a fallback.
- **Actions**: double click opens the Alternatives dialog of that game's slot (modal over this dialog: its parent is the dialog); the context menu has View
  Alternatives..., Use Local Image..., Use Local Image and Make Preferred..., Lock / Unlock; a file dropped on a cell is that game's local image (the first
  image file of the drop). Each is one undo step, through `LocalMedia` / `MediaSelection`. After a change the list is rebuilt, the page position is kept
  (moved back only when the page no longer exists) and the changed cell updates in place. A change made elsewhere (undo) updates it too.
- **Modal over the main window**, because it works on the project and the scrape cache; while a job (or any external run) works on the cache the
  changing actions are off and say so (viewing alternatives stays possible), the same gate as the Media panel. It closes when the project closes.
  Errors are logged, shown in the status bar and in a message dialog.

### Add Local Media

`Views/RetroAddLocalMediaDialog`. "Add Local Media..." is in the Media panel's context menu (after the two Use Local Image entries) and a button in its
header. It lists only the media types the game (or system) has no node for yet (`LocalMedia::MissingGameTypes` / `MissingSystemTypes`, names from
`MediaTypeNames`), a file field with Browse..., a "Make preferred" check box and Add / Cancel. Add goes through `LocalMedia::AddGameMedia` /
`AddSystemMedia` (one undo step). An error (no file, missing file, not an image, a file inside the cache's own folders, a busy cache) is shown in the dialog
and logged, and the dialog stays open; success closes it.

### Missing-media badges

`Views/RetroMissingMediaDecorator` (a `GDEProjectTreeDecorator`; the library already allowed a suffix, a colour token and a tooltip, so nothing was added
there). A game shows the worst priority among its configured slots that have no image, a system the worst of its effectively included games:
` [H]` (`@Error`), ` [M]` (`@Warning`), ` [L]` (`@TextMuted`) from `Scraper/Media/MissingMediaText`; the tooltip says "Missing: Box Front (High),
Screenshot (Low)" for a game and "3 games miss media: 1 High, 2 Low" for a system. The data comes from `MissingMediaIndex` over the editor's command stack,
which computes a game when its row is asked about and keeps the answer until the project changes that game, so `Decorate` is a lookup. The badges are shown
only with a scrape cache folder and at least one configured slot, and with the option "Show Missing Media Badges" (group Project Tree of the Retro Manager
options page, on by default) on. A run that changed the cache (`CacheChanged`: scrape, verify) makes the index look at the files again.

Measured (Debug build, made-up project, 4000 games in one system, three slots, nothing scraped; `RetroMissingMediaBadgeTests.cpp`, the count can be
changed with the environment variable `RETROMANAGER_BADGE_GAMES`): the first 60 rows 2.7 ms; the system row, which needs every game, 147 ms once; all 4000
rows 21 ms (5 microseconds a row), the same again 21 ms; one edit 13 ms and the repaint after it 3.4 ms. The system row is the only place where the cost
grows with the collection, and only once between changes; Release is several times faster.

### Maintenance commands

In the Scrape submenu after a separator, in this order. All are disabled without a project and cache folder and while a job runs, and report to the
Output panel and the status bar.

- **Re-evaluate Best Matches**: `ScrapeRunJob` with the re-evaluate kind, applied in one undo step (no step when nothing changes). The scope is the
  selected games, else the selected system, else the project. The report counts changed, stayed (of which pinned), skipped and failed slots, and the locked
  slots that were not touched (`ScrapeSnapshot::slotsLocked` is now counted for this purpose too).
- **Verify Media Cache**: a confirmation first (records whose file is missing are removed from `MediaCache.dat`; no file is deleted; the record count),
  then `MediaCacheVerifier::Verify` on a worker under the progress dialog (`MediaCacheVerifyJob`; cancelling removes nothing). The report: removed per
  system, kept (peeked only, own files that are missing, unknown platform), and the project's nodes that now point at a missing file (count, the first 50
  listed). The panel and the badges look at the files again. The question reads `MediaCache.dat` for the record count on the main thread.
- **Update ScreenScraper Cache**: the cache fill with `refreshOlder` on, so entries older than the configuration's `ScreenScraperCacheRefreshDays` are asked
  again. Fill ScreenScraper Cache leaves existing answers alone; the two descriptions say so and point at each other.
- Repair Cross-Game Storage Locations is not offered.

Tests: `Ui/RetroBulkClassifyDialogTests.cpp`, `RetroAddLocalMediaDialogTests.cpp`, `RetroMissingMediaBadgeTests.cpp`, `RetroMaintenanceCommandsTests.cpp`,
`MediaMaintenanceTextTests.cpp`. Not seen on a real screen.

### Threading and what is tested

Main thread: the model, the panel, the dialog, the cache reads for the marks and for the list (one `MediaCache.dat` read per refresh of the cache), the
selection through `MediaSelection` (short; it takes the cache lock itself). Workers: the fetch, the thumbnails. Tests (headless, on SDL's dummy driver, a
fake HTTP client, a fake login store, a temp cache): the panel follows game, system and other selections; cells for resolved, missing, fallback-filled
(`Slot > Type`), mix-source and orphan nodes; updates after a scrape, undo and redo; the size setting (and that the other settings key stays); the context
menu enabled states (also while a job runs); Use Local Image through a path and through the file dialog's answer, and its errors; a dropped file (and empty
space, and a text file first); lock and unlock; Scrape Game with a node selected; the marks asked once for painted cells; painting. The dialog: cached
pictures at once, the fetch's records arriving, the gating of the scrape commands, Select and Select and Make Preferred (one undo step, the pin in the
reloaded `MediaCache.dat`, pin kept after undo), every gesture, closing during the fetch (project unchanged, cache given back), a choice during the fetch, the
cached-only dialog while a job runs, a failed choice, an orphan and a system slot.
Not seen on a real screen.

### Videos and manuals (stage 10)

`Docs/Design/VideosAndManuals.md` has the whole design; what changes in these views:

- A slot whose media type is `Video`, `VideoNormalized` or `Manual` (`MediaKinds`) is a file, not a picture. Its cell in the Media panel shows
  a kind icon with the file's extension and size ("MP4, 12.3 MB"), or "No Video" / "No Manual"; no thumbnail is loaded and nothing decodes
  the file.
- The cell's menu has **Open in Default Program** and **Show in Folder** (on every cell that shows a file, see Actions), through the library's
  `GDFileOpener`: `RetroEditorExtensions` owns the platform opener and gives it to the Media panel; tests install a fake through
  `RetroEditorExtensions::SetFileOpenerFactory` (the UI tests' `main()` does, and a test checks that the start-up path without the factory installs a
  `GDWindowsFileOpener`, never calling it). Errors of the opener are shown like the panel's other errors (log, status bar, message dialog).
  The Alternatives dialog, the image browser and the Mix tab do not have the two commands (their cells are candidates and sources, not the slot's file);
  not added. There is no playback in the application.
- Use Local Image is disabled on these cells, and Add Local Media and Bulk Classify leave such media types and slots out. In the
  Alternatives dialog an entry of such a record is drawn with the same kind icon, extension and size instead of a picture.
