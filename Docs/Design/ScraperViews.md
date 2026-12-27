# Scraper views

Design of stage 7 (see `Docs/Tasks/2026-12-27-scraper-views.md`). Built on `Scraping.md` and `ScrapeCache.md`.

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

`AlternativeCounts`: the node's `HasAlternatives`; more than one cache record for a chain type; the ScreenScraper shard knowing a media of a
chain type; the LaunchBox index having more than one image of a type. No network, no writes.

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
