# Import services

Code: `App/Src/Import` (import), `App/Src/Hashing` (`HashGames*`). UI-free. Tests: `ImportPlannerTests`, `ImportServiceTests`,
`ImportRunnerTests`; perf: `RetroManagerSourcesPerf --phase import`. Reading sources and game lists is in `Sources.md`.

## The five commands

Import Data, Import New Games, Prune Missing Games, Update Metadata, Import Game IDs (`ImportCommandKind`). Each is one
`ImportRequest { kind, systems, games, options, sourcesOverride }`; an empty `systems` list means every `RetroSystem` of the project
(systems are never created by an import). `ImportService::Run` is the synchronous core (tests, tools); `ImportRunner` is the same on a
`GDWorkerPool` with progress and cancel.

## Phases

1. **Snapshot** (main thread, `ImportSnapshotBuilder`): the sources of Games Config in priority order (flags, paths, media pattern, metadata
   map), the wanted systems and their games as plain `ImportGameValues`. Relative source paths are resolved against the project folder.
2. **Read** (workers, `ImportReader`, `ImportReadTask`): per system and source, the `gamelist.xml` and, when the source supplies ROMs, a
   `RomScanner` scan of the system folder beside it (see "ROMs the list does not mention"), the media of each entry (a path from the list, kept only when the file exists; or found by the source's
   search pattern). Sources are opened once and lazily (`ImportSourceSet`); one that cannot be opened is a problem, not a failure. Output is
   plain value records; workers never touch the model.
3. **Plan** (pure, `ImportPlanner::Plan(snapshot, readData)`): creates, updates (old values to new, one `ImportPropertyChange` per changed
   property), excludes, each with a reason, plus counts and notes. Games that no source lists get a second look by base name (the file may
   be there under another extension): `ImportPlanner` returns relink queries, the runner answers them by I/O (`FindRelinks`) and plans again.
4. **Apply** (main thread, `ImportApplier`): ONE `GDTransaction` for the whole import, so one undo step. It works in slices (default 100 ms,
   at least one item) so the window stays alive; an uncommitted applier undoes itself. Everything is validated against the live project: a
   system or game that is gone, a game already excluded, a value the user changed since the snapshot - each is skipped and noted, never an
   error. `IsIncluded` is changed through `GDSetPropertyCommand`, which invalidates the included counts.

A plan with nothing to do pushes no command: **a second identical import creates no undo entry and leaves the document not dirty.**

## Rules

Matching order, per entry: ROM path, ScreenScraper id (if not 0), game id (if not 0), RetroAchievements hash (not empty, not all zeros), then
the name (white space collapsed, ASCII lower case). The first source (priority order) that supplies ROMs and lists a game claims it; entries
of later sources for a claimed game are ignored (`lowerPriorityEntries`).

- Skipped entries: no `romPath`; a path containing `ar_sprg.zip`; a game-list entry without description (not an entry found by a folder
  scan). `ImportOptions` holds the switches.
- Import Data: creates unknown games, refreshes known ones. Only non-empty fields of the entry overwrite. Play state (favorite, hidden,
  kid, play count, last played, game time) is copied into a game only when it is created. `MultiDisk` is always copied. Fields the user
  or the scraper set (`MetadataOrigins` other than Source) are never overwritten. Dates are normalised with `GameListValues::NormalizeDate`.
- Import New Games: only creates; matched games are not touched.
- Prune Missing Games: excludes (`IsIncluded` false) included games whose ROM path is in no list; needs at least one list.
- Update Metadata: media only. The media paths, the `SourceFor...` references and custom media of included games (or of the games given in
  the request) are cleared and resolved again from the metadata sources.
- Import Game IDs: sets `GameId` where the ROM path is an exact match.
- Exclusion in Import Data: an included game that no ROM source claimed is excluded, only in a system that some ROM source has at all.
- Media: with no map entries every tag is taken; Include mode uses `src -> dst` (empty `dst` means `src`); Exclude mode takes all but the
  listed tags. For each tag the first metadata source in priority order wins; a tag that is not one of the 15 standard kinds becomes a
  custom medium. A `manuals/<name>.*` file is used when the entries name no manual and the source does not exclude it. A source with a
  `MediaSearchPattern` finds files by `{Tag}` / `{GameName}` (case-insensitive glob in the last path part) for every ROM path the
  other sources supply.
- Games found by a folder scan: the name is the file name without its last extension and `RomPath` is `./<relative path>`.
- **ROMs the list does not mention.** A source that supplies ROMs (`UseForRoms`, and a command that takes entries from it: Import Data,
  Import New Games, Prune Missing Games) is read twice for each system: its `gamelist.xml` if there is one, and always a scan of the
  system folder. A scanned ROM becomes an entry (`fromScan`, default name, `./<relative path>`) unless the list covers it
  (`ImportScanMerge::AddUncovered`). This is what EmulationStation does: it shows every ROM file of the folder and uses the list only
  for metadata, and a stock list names a single game. Rules:
  - *Covered* = an entry has the same path after `\` becomes `/` and a leading `./` or `/` is removed; case is **not** ignored (the
    planner matches ROM paths exactly, and an image is case-sensitive: `a.sfc` and `A.sfc` are two files there). A ROM is also
    covered when an entry names a folder above it (a listed folder game such as `./Game.ps3`): the files inside it are not games of
    their own. No I/O is needed for this; it is a lookup of the folders of each path.
  - Playlists are not new rules: the scanner already hides the discs an `.m3u` names and the tracks a `.cue` names, whether or not the
    list mentions the playlist. A listed playlist is found by the scan, covered by its entry, and its members are hidden. A playlist
    the list does not mention becomes a game (its members hidden). Discs a list names one by one stay separate games, as listed.
  - Media folders (`media`, `images`, `videos`, `manuals`, ...), `gamelist.xml`, hidden names and files whose extension is not one
    of the system's are never scanned in (the scanner's rules, with or without a list).
  - A system with no ROM extensions in the system table is not scanned; the list entries are imported as before.
  - A source read for metadata only (`UseForMetaData` without `UseForRoms`), and Update Metadata and Import Game IDs, read the list
    only. Scanned entries carry no metadata; a fuller list read later matches them by ROM path and fills them in (no duplicate).
  - When a list was partial the summary says so per system and source: "snes / Image: 1 ROM(s) from the game list, 3763 more found by
    scanning the folder".
  - Prune Missing Games counts scanned ROMs as present: a game whose ROM is in the folder but not in the list is kept (it used to be
    excluded when a list existed).
- Names: any text is a name, including `/`, `:` and the same name twice in a system. A second entry of the same source that matches an
  already claimed game only by id, hash or name (not by ROM path) becomes a new game; this is what lets duplicates import.

## Differences from the old Batocera Manager

- The old import required a `gamelist.xml` and had no folder scan (`Docs/PlanningDocs/SourceSurvey.md`), so a ROM missing from the list
  was never imported. Here a source that supplies ROMs is scanned beside its list (above); the old behaviour would have imported one game
  from a stock image.
- Origin-protected fields (typed by the user or scraped) are not overwritten; the old code had no origins.
- Duplicate names and shared ids of one source import as separate games; the old code dropped them.
- Entries with an empty ROM path are skipped; scanned entries are exempt from the description rule; dates are normalised on import.
- A source that only supplies metadata (`UseForMetaData` without `UseForRoms`) supplies media, as in the old code; text metadata comes
  from the claiming ROM source only. The tooltip of `UseForMetaData` says so.
- Pattern sources resolve media for all ROM paths, without a game list.
- Import never removes a game; it excludes.
- The name key is ASCII lower case, not Unicode.
- Import does not hash. (Hashes in a game list are copied.)

## Hash Games

`HashGamesRunner` / `HashGamesService::Run(document, stack, HashGamesRequest, table)` hash the ROM of every game of the requested systems
(or the project) that has a ROM in a source and lacks CRC-32, MD5 or SHA-1 (arcade systems are not hashed). One prepare task per source
stats the files, a `RomHashBatch` per source hashes them with the `RomIndex` at the `RomIndexLocation` choice
(`mayWriteIntoSource`, default true), and the values land in one transaction ("Hash Games"). A value a game already has is kept; a game
or value that changed meanwhile is skipped. `RetroGame` has the read-only property `Sha1`.

## Not done here

`ScraperSystem` / `ScraperGame` creation for imported systems and games is left to stage 6 (it depends on the scraper design).

## Measurements (Release, Threadripper 3970X, 25 systems, 50,000 made-up games with an image each, folder source)

See the task document, "Step 4 decisions".

Memory and undo of the 50,000-game import (`RetroManagerSourcesPerf --phase import`, Release; `--heap-in-run 1` adds heap walks inside the first import):

| | Before | After |
|---|---|---|
| First import (read / plan / apply, wall) | 0.25 / 0.42 / 1.50 s, 2.20 s | 0.25 / 0.43 / 0.52 s, 1.24 s |
| Longest main-thread stall while applying | 0.12 s | 0.10 s (the slice budget) |
| Peak working set of the import | 2.13 GB | 0.34 GB |
| Heap in use after the import (runner gone) | 2.03 GB | 0.12 GB |
| Undo / redo | 2.83 s / 0.30 s | 0.10 s / 0.18 s |
| Clearing the command stack | 0.38 s | 0.004 s |

The cost was in the library, not in the import: each `GDAddChildCommand` kept two snapshots of all its siblings' orders (about 1.8 GB over
the import), and removing a game removed its site from the 50,000-entry list of the source it references by a linear search from the front
(undo was quadratic). Both are fixed in `GenericDataEditor` (`GDAddChildCommand`, `GDReferenceIndex`).
