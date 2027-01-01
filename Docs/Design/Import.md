# Import services

Code: `App/Src/Import` (import), `App/Src/Hashing` (`HashGames*`). UI-free. Tests: `ImportPlannerTests`, `ImportServiceTests`,
`ImportRunnerTests`, `ImportPartialListTests`, `GameFileTests`; perf: `RetroManagerSourcesPerf --phase import`. Reading sources and game lists is in `Sources.md`.

## The five commands

Import Data, Import New Games, Prune Missing Games, Update Metadata, Import Game IDs (`ImportCommandKind`). Each is one
`ImportRequest { kind, systems, games, options, sourcesOverride }`; an empty `systems` list means every `RetroSystem` of the project
(systems are never created by an import). `ImportService::Run` is the synchronous core (tests, tools); `ImportRunner` is the same on a
`GDWorkerPool` with progress and cancel.

## Phases

1. **Snapshot** (main thread, `ImportSnapshotBuilder`): the sources of Games Config in priority order (flags, paths, media pattern, metadata
   map), `MameListXmlPath`, the wanted systems and their games as plain `ImportGameValues`. Relative source paths are resolved against the project folder.
2. **Read** (workers, `ImportReader`, `ImportReadTask`): per system and source, the `gamelist.xml` and, when the source supplies ROMs, a
   `RomScanner` scan of the system folder beside it (see "ROMs the list does not mention"), the media of each entry (a path from the list, kept only when the file exists; or found by the source's
   search pattern). Sources are opened once and lazily (`ImportSourceSet`); one that cannot be opened is a problem, not a failure. Output is
   plain value records; workers never touch the model. After the lists, the MAME file is read when it is needed (`ImportReader::ReadMame`; in
   the runner on the planning worker, with the same cancel flag).
3. **Plan** (pure, `ImportPlanner::Plan(snapshot, readData)`): creates, updates (old values to new, one `ImportPropertyChange` per changed
   property), excludes, each with a reason, plus counts and notes. Games that no source lists get a second look by base name (the file may
   be there under another extension): `ImportPlanner` returns relink queries, the runner answers them by I/O (`FindRelinks`) and plans again.
4. **Apply** (main thread, `ImportApplier`): ONE `GDTransaction` for the whole import, so one undo step. It works in slices (default 100 ms,
   at least one item) so the window stays alive; an uncommitted applier undoes itself. Everything is validated against the live project: a
   system or game that is gone, a game already excluded, a value the user changed since the snapshot - each is skipped and noted, never an
   error. `IsIncluded` is changed through `GDSetPropertyCommand`, which invalidates the included counts.

A plan with nothing to do pushes no command: **a second identical import creates no undo entry and leaves the document not dirty.**

## Rules

Matching order, per entry (ROM path only across extra games, "Sources of extra games"): ROM path, ScreenScraper id (if not 0), game id (if not 0), RetroAchievements hash (not empty, not all zeros), then
the name (white space collapsed, ASCII lower case). The first source (priority order) that supplies ROMs and lists a game claims it; entries
of later sources for a claimed game are ignored (`lowerPriorityEntries`).

- Skipped entries: no `romPath`. What else is not a game: "Games and additional files".
- Import Data: creates unknown games, refreshes known ones. Only non-empty fields of the entry overwrite. Play state (favorite, hidden,
  kid, play count, last played, game time) is copied into a game only when it is created. `MultiDisk` is always copied. Fields the user
  or the scraper set (`MetadataOrigins` other than Source) are never overwritten. Dates are normalised with `GameListValues::NormalizeDate`.
- Import New Games: only creates; matched games are not touched.
- Prune Missing Games: excludes (`IsIncluded` false) included games whose ROM path is in no list; needs at least one list.
- Update Metadata: media only. The media paths, the `SourceFor...` references and custom media of included games (or of the games given in
  the request) are cleared and resolved again from the metadata sources.
- Import Game IDs: sets `GameId` where the ROM path is an exact match.
- Exclusion in Import Data: an included game that no ROM source claimed is excluded, only in a system that some ROM source has at all
  (of the game's own kind, "Sources of extra games").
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
  - Playlists (`.m3u`, `.cue`, `.gdi`): the discs and tracks a playlist names are parts of its game, whether or not the list mentions
    the playlist. A listed playlist is found by the scan and covered by its entry. A playlist the list does not mention becomes a game
    (unless the list is marked complete). Discs a list names one by one, without naming the playlist, stay separate games, as listed.
  - Media folders (`media`, `images`, `videos`, `manuals`, ...), `gamelist.xml`, hidden names and files whose extension is not one
    of the system's are never scanned in (the scanner's rules, with or without a list; playlists as above).
  - A system with no ROM extensions in the system table is not scanned; the list entries are imported as before.
  - A source read for metadata only (`UseForMetaData` without `UseForRoms`), and Update Metadata and Import Game IDs, read the list
    only. Scanned entries carry no metadata; a fuller list read later matches them by ROM path and fills them in (no duplicate).
  - When a list was partial the summary says so per system and source: "snes / Image: 1 ROM(s) from the game list, 3763 more found by
    scanning the folder" (parts and files that are not games are not counted here).
  - Prune Missing Games counts scanned ROMs as present: a game whose ROM is in the folder but not in the list is kept (it used to be
    excluded when a list existed).
- Names: any text is a name, including `/`, `:` and the same name twice in a system. A second entry of the same source that matches an
  already claimed game only by id, hash or name (not by ROM path) becomes a new game; this is what lets duplicates import.

## Sources of extra games (`NewGamesNotIncluded`)

ROM hacks and homebrew lie in folder trees of their own beside the collection. Such a tree is a further source with
`NewGamesNotIncluded` on (default off). Its games appear in the same systems, switched off; the user ticks the wanted ones. Below, a
game is *extra* when its `SourceForRom` refers to a source of the project with the setting on, and *ordinary* otherwise, also when it
has no source or the source was removed.

- **Creating** (Import Data, Import New Games): a game such a source supplies is added with `IsIncluded` false
  (`ImportGameCreate::isIncluded`). A game already in the project keeps its `IsIncluded`, whatever is switched on or off later. The
  summary says how many of the added games are not included.
- **Matching is by ROM path only**, in both directions: an entry of such a source matches by ROM path or not at all, and an extra game
  is matched by no other key (a hack is usually named, and often identified, like its original). An extra game that an ordinary source
  claims by its path is ordinary from then on.
- **The same ROM path in two sources is one game**, of the source that comes first, as for any two sources. So an extra source placed
  above the collection takes over a game with the same path (it becomes extra, its `IsIncluded` unchanged; a new one is added not
  included). Place the extra sources below the collection.
- **No relink by base name** across the two: an extra source never answers the search for a moved ordinary game, and extra games are
  not searched for at all. A hack whose file is renamed is a new game (not included), and the old one is excluded.
- **Missing games** (Import Data, Prune Missing Games): an ordinary game is excluded only when an ordinary source has its system, an
  extra game only when an extra source has it; otherwise a note says how many were left. Without this an unreachable collection would
  have its games excluded because a hacks folder on another disk has the system, and the other way round for the ticked hacks.

## Games and additional files

Import Data and Import New Games ask of every entry, listed or scanned, whether it is a game. `GameFileClassifier` decides; it is pure
and takes `GameFileFacts` that the reader (playlists and folders, `ImportScanMerge::MarkParts`) and the planner (MAME list, settings,
file type) collect. It answers **game**, **part of a game**, **not a game** or **unsure**, with a reason. The first answer counts:

| # | Check | Listed entry | Scanned file |
|---|---|---|---|
| 1 | System with `usesMameDeps`, and the set (`.zip`, `.7z`) is a BIOS, a device or not runnable in the system's arcade list | not a game | not a game |
| 2 | Named by an `.m3u`, `.cue` or `.gdi` | part, only when the playlist is listed too | part |
| 3 | In a folder named after a set of an arcade system beside it (`<set>/x.chd` with `<set>.zip` or `.7z`), or `roms/<name>.zip` beside `<name>.daphne` | part, only when that set or `.daphne` is listed too | part |
| 4 | A document, picture, video or save file type that the system does not use | not a game | (the scan takes only the system's types and playlists) |
| 5 | A set that a listed set depends on (parent, BIOS, device; `MameDependencies::Closure`) | - | not a game: needed by another set |
| 6 | `GameListIsComplete` and there is a list | game (but see 7) | not a game |
| 7 | No description | with `SkipEntriesWithoutDescription`: not a game, also in a complete list. Else unsure, unless the list is complete | - |

- Listed paths are compared as `ImportScanMerge::CoverKey` (case kept); arcade set and `.daphne` names in lower case.
- Games and unsure ones are imported. **A game that is already in the project under that ROM path is matched, refreshed and not excluded
  whatever the checks say.** A rejected entry matches by ROM path only, never by id, hash or name.
- Prune Missing Games, Update Metadata and Import Game IDs do not ask: Prune looks only at whether the file is there (parts included).
- **Arcade lists** (`MameListXmlPath`, `FbneoListPath`; `ArcadeLists`): read once per import, MAME's only when a source that supplies games
  has a system with `usesMameDeps`, FBNeo's only when that system is `fbneo` or `neogeo`. For those two a set, and each parent on the way,
  is looked up in FBNeo's list first and then in MAME's; `mame` uses MAME's only. Neither set: checks 1 and 5 are skipped and one note says
  so. Only FBNeo's set: the note is about the `mame` system alone. A list that cannot be read: one problem, and the import goes on without it.
- **Summary**: per reason one line with the count and up to five names, over all systems, each file once; unsure games (those created)
  have their own line. Entries without a ROM path are counted as skipped entries.

## Differences from the old Batocera Manager

- The old import required a `gamelist.xml` and had no folder scan (`Docs/PlanningDocs/SourceSurvey.md`), so a ROM missing from the list
  was never imported. Here a source that supplies ROMs is scanned beside its list (above); the old behaviour would have imported one game
  from a stock image.
- Origin-protected fields (typed by the user or scraped) are not overwritten; the old code had no origins.
- Duplicate names and shared ids of one source import as separate games; the old code dropped them.
- Entries with an empty ROM path are skipped; dates are normalised on import.
- The old import always skipped a listed entry without a description; here that is a setting of the source, off by default.
- A source that only supplies metadata (`UseForMetaData` without `UseForRoms`) supplies media, as in the old code; text metadata comes
  from the claiming ROM source only. The tooltip of `UseForMetaData` says so.
- Pattern sources resolve media for all ROM paths, without a game list.
- Import never removes a game; it excludes.
- The name key is ASCII lower case, not Unicode.
- Import does not hash. (Hashes in a game list are copied.)

## Hash Games

`HashGamesRunner` / `HashGamesService::Run(document, stack, HashGamesRequest, table)` hash the ROM of every game of the requested systems
(or the project) that has a ROM in a source and has no MD5 (arcade systems are not hashed). MD5 is enough to identify a game, so a file
is not read again for a missing CRC-32 or SHA-1; a game that is hashed gets all three where empty. ROM paths ending in `.m3u` are left
out (the hash of the small text file identifies nothing) and the result counts them. One prepare task per source
stats the files, a `RomHashBatch` per source hashes them with the `RomIndex` at the `RomIndexLocation` choice
(never in the source when `mayWriteIntoSource` is false, default true, or the source has `NeverWriteIntoSource`: then the source is not
even probed, and the index is beside the project), and the values land in one transaction ("Hash Games"). A value a game already has is kept; a game
or value that changed meanwhile is skipped. `RetroGame` has the read-only property `Sha1`.

## Write Missing Checksums to Source

`Retro.WriteMissingChecksums` fills empty or absent `<crc32>` and `<md5>` in the game lists of one selected source. It does not change
the project and takes no value from it. It is refused, before anything is touched, for a source with `NeverWriteIntoSource`, a disk
image or a folder that is not there; a source whose lists that need values all cannot be written is refused after the look.

1. **Look** (`SourceChecksumLook`, on a worker): every system folder with a `gamelist.xml`. Left out: arcade systems, entries without a
   path, paths that are absolute or lead outside the system folder, missing files, folders, and `.m3u`, `.cue`, `.gdi`, `.scummvm`,
   `.daphne` (they only name other files).
2. **Preview** (`RetroChecksumPreviewDialog`): a row per system with something to fill; Cancel is the default.
3. **Hash and write** (`SourceChecksumRunner`), one system after the other: a `RomHashBatch` with the ROM index beside the project
   (never the one in the source), then `ChecksumListWriter`. A file that fails to hash, and a zip that cannot be read, is reported and
   not filled. Cancel keeps the lists already written.

`ChecksumListWriter` replaces the list through `GameListReplacer` (which `RetroImageTool merge-apply` uses too). It leaves a list
alone when its bytes differ from those of the look, when it is a link, or when a `gamelist.xml.tmp` is in the way. It copies the old
list to `gamelist.xml.<YYYYMMDD-HHMMSS>.bak` (a number is added when that name is taken), then replaces the list through
`gamelist.xml.tmp`.

`GameListHashEditor` edits the bytes (pure). It accepts only well-formed UTF-8 (with or without BOM) without a document type
declaration. Every byte outside the filled elements stays. An empty or self-closing element gets the value; an absent one is added
after the last content of the entry, with the last child's indentation and line ending, or on the same line when that child shares its
line. Values are upper-case hex. Before the bytes are returned they are checked: they parse, have the same entries in the same order,
read back the values, and equal the old bytes once the filled elements are removed from both.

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
