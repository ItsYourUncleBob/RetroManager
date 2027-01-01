# Import: tell games from additional files, and leave a source untouched

Approved by the user on 2026-12-31. Background and measurements: `Docs/PlanningDocs/CollectionAsSource.md`, sections 3, 4
and 6 (changes R1, R2 and R3).

## Goal

- **R1** A complete game list without descriptions imports correctly, and additional files (BIOS sets, discs of a playlist,
  tracks, companion files) are not imported as games.
- **R2** A source can be marked so that RetroManager never writes into it.
- **R3** Compute Hashes does not read files whose MD5 is known already, and does not hash playlists.

## Plan

### Settings

Three properties on `RetroFilesSource`, all default false:

| Property | Group | Meaning |
|---|---|---|
| `GameListIsComplete` | Usage | Where a system has a `gamelist.xml`, a file it does not name is not a game. A system without a list is scanned as before |
| `SkipEntriesWithoutDescription` | Usage | A listed entry without a description is not imported (the old fixed rule; useful for some disk images) |
| `NeverWriteIntoSource` | Usage | Nothing is written into this source: the hash index is kept beside the project |

`ImportOptions::skipEntriesWithoutDescription` goes away; the setting of the source replaces it.

### R1: the checks

One UI-free class decides (`Import/GameFileClassifier`), pure, from facts the reader collected. Result: `Game`, `PartOfGame`,
`NotAGame` or `Unsure`, with a reason (an enum with a text). First answer counts:

| # | Check | Listed entry | Scanned file |
|---|---|---|---|
| 1 | System with `usesMameDeps`, and the set is a BIOS, a device or not runnable in the file of `MameListXmlPath` | not a game | not a game |
| 2 | Named by an `.m3u`, `.cue` or `.gdi` | part, only when the playlist itself is listed too | part |
| 3 | Lies in a folder named after an arcade set of the same system (`<set>/x.chd` with `<set>.zip`), or is `roms/<name>.zip` beside `<name>.daphne` | part, only when that set or `.daphne` is listed too | part |
| 4 | File type | not a game when it is a document, picture, video or save file type and not one the system uses; any other unknown type stays a game | as today: only the types the system uses |
| 5 | Unlisted set that a listed one depends on (parent, BIOS, device), from the same MAME file | does not apply | not a game here; it is needed by another set |
| 6 | `GameListIsComplete`, and there is a list | game | not a game |
| 7 | No description | with `SkipEntriesWithoutDescription`: not a game. Else, when the list is not marked complete: unsure | does not apply |

- **Playlists.** The scanner reads `.m3u`, `.cue` and `.gdi` whether or not the system table lists that type. An `.m3u` of a system that
  does not list `.m3u` is a candidate itself only when it names at least one candidate file.
- **MAME file.** Read once per import on a worker (`MameDependencyReader::ReadCached`), only when a system with `usesMameDeps` is
  imported and the path is set. `MameDependencyReader` also keeps `isdevice` and `runnable`. Not set: checks 1 and 5 are skipped, and one
  note says so. Unreadable: one problem, and the import goes on without them.
- **What is imported:** games and unsure ones. Parts and non-games are not.
- **A game that is already in the project under that ROM path is treated as today** (matched, refreshed, not excluded), whatever the
  checks say: the project already decided. Prune Missing Games looks only at whether the file is there, so it keeps its rule.
- **Summary.** Per reason one line with the count and up to five names, over all systems. "Unsure" has its own line. Entries without a ROM
  path and `ar_sprg.zip` keep their rule and count.

### R2

`ImportSourceInfo` carries the setting. `HashGamesRunner` keeps the index of such a source beside the project, without the probe
(`RomIndexLocation::CanWriteFolder`), which creates a file. Look for any other place that writes into a source, and make it respect the setting.

### R3

`HashGamesRunner` takes only games whose MD5 is empty, and leaves out ROM paths ending in `.m3u`. The result says how many playlists
were left out. For a game that is hashed, all three values are still filled where empty.

### Documents and tests

`Docs/Design/Import.md`, `Docs/Design/Sources.md` (scanner), `Docs/Design/ProjectData.md` (sources), `Docs/Design/Export.md` (MAME reader).
Tests for each check in both columns, the settings, summary, idempotent second import, and the hash rules. The class tables and round trip
tests cover the new properties.

## Status

- [x] R1 settings and classifier
- [x] R1 reader, scanner, MAME reader
- [x] R1 planner and summary
- [x] R2
- [x] R3
- [x] Design documents
- [x] Reviewed; Debug and Release tests and the headless check pass
- [x] Import checked in memory against the collection (read only)

## Notes / Open questions

- **Trial import** (2026-12-31, Release, MAME 0.277 list set, 40,566 listed games in 35 systems): 40,562 games created in 21 s with
  `GameListIsComplete`, 40,565 without it. The difference is the three extra ScummVM start files. Left out of the listed entries: the three
  text files and `ar_sprg.zip`. One problem reported: a disc image with the wrong extension (`.gdi`), a known fault of the collection.
- The fixed rule that skips `ar_sprg.zip` is removed later, by the user's decision: `2026-12-31-write-missing-checksums.md`.
- Where the implementation goes beyond the table: `SkipEntriesWithoutDescription` also works on a complete list; a `.cue` or `.gdi`
  of an unlisted type becomes a candidate like an `.m3u`; a `<name>.daphne` folder is a scan candidate. `Docs/Design/Import.md` and
  `Sources.md` describe the final rules.

- Existing projects: a source no longer skips listed entries without a description unless the setting is on.
- Writing missing checksums into a source's own game list is its own task, `2026-12-31-write-missing-checksums.md`.

## Outcome

Done and verified on 2026-12-31; closed by the user on 2027-01-01.

- Import tells games from additional files: a complete game list decides, and arcade BIOS, device and parent sets are recognised from MAME's
  list. Three settings per source: `GameListIsComplete`, `SkipEntriesWithoutDescription`, `NeverWriteIntoSource`.
- The rules are in `Docs/Design/Import.md`.
