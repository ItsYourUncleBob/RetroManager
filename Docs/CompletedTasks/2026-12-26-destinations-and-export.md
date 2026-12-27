# Stage 5: destinations and export

## Goal

The collection reaches a folder (a staging folder, or a device's share mapped as a folder) and can be updated in place:
ROMs, game lists, the media that came with the sources, and BIOS files. After this stage RetroManager replaces the old
BatoceraManager for export. Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 5, sections 5.4, 6 and 7.3, decisions
D11, D25, D26 and D27. Facts about the old code: `Docs/PlanningDocs/SourceSurvey.md` (Export).

Rules that hold for every step:

- A destination is a folder; nothing is ever written into a disk image (D25). Sources are read only.
- Export never deletes or replaces a file it did not write: only files recorded in the destination's manifest
  (`<root>/.retromanager/Manifest.json`) are removed or replaced. Unknown files, saves and device play state survive.
- `gamelist.xml` is merged, written atomically, with a backup of the one that was there (D11).
- Logic is UI-free in `RetroManagerCore` (`App/Src/Export`), with doctest tests on temporary folders and made-up data.
  No test or development code writes to a real collection or device. The one real-data run of this stage reads the
  user's sources and writes only to the trial folder the user named (D26).

## Plan

### Step 1 - manifest, plan and copy (UI-free)

- `ExportManifest`: read and write `<root>/.retromanager/Manifest.json` (per file: path relative to the root, size,
  modification time, what it came from); atomic write; a manifest that cannot be read stops the export (never guessed).
- ROM artifacts of a game (ported from the old `CollectRomArtifacts`): the ROM file; `.m3u` and the discs it names;
  `.cue` and its tracks; daphne and scummvm folders; a sibling folder of the same name; system-root text files.
- Source media of a game as imported (images, videos, manuals named by the source's game list) when the destination
  takes media.
- `ExportPlanner` (pure): from a snapshot of the project (included systems and games), the destination's settings, the
  manifest and a listing of what is at the destination, the plan: files to add, replace, keep and remove, with sizes.
  A file is unchanged when its size and modification time match the manifest (hash when in doubt). Removal only of
  manifest files that are no longer wanted. Modes: everything, changes only, metadata only, game lists only.
- `ExportExecutor`: runs a plan with worker threads; copy to a temporary name then rename; progress; cancel at file
  level; a failed copy is reported and the export is marked failed; the manifest is updated as files land, so an
  interrupted export can continue.

### Step 2 - merging game list writer

- `GameListWriter` (library `XmlDocument`): update or add the project's games in the destination's `gamelist.xml`,
  remove games RetroManager wrote earlier and no longer wants, keep unknown elements and entries it does not own, keep
  device-side fields when `KeepDeviceState` (play count, last played, game time, hidden; the device wins on favourite and
  kid-game flags, D11; the project's `MakeFavorite` / `MakeKidGame` apply to games new to the destination), write
  `SortName`; atomic with backup.

### Step 3 - BIOS (D27)

- Console BIOS: the list is read at run time from `bios/readme.txt` of any source marked `UseForBios` (image or folder);
  its headings are mapped to system ids by names kept in `Systems.json`; the files found in the sources are copied to
  `<root>/bios`. No source with a list: a warning, no console BIOS.
- Arcade dependencies: from a MAME `-listxml` file the user names in a setting of the Games Config; parent, BIOS and
  device sets of every included arcade game, recursively; CHD folders only for BIOS sets. Without the file: arcade
  games are exported without dependency sets, with a clear warning.
- Neither of the old tool's two data files is added to the repository.

### Step 4 - commands and dialogs

- Export Data, Export New Data, Export Metadata Only, Export Gamelists on the selected `Destination` (or ask which);
  a plan summary dialog (add, replace, remove, sizes) before anything is written; the modal progress dialog with
  Cancel; the summary in the Output panel; `LastExport` set.
- UI tests on the dummy driver; the headless recordings change only where a menu gains entries.

### Step 5 - trial run and measurements

- Export of the user's real project (read only) to the trial folder; a second export copies nothing; measurements.

### Step 6 - documentation

`Docs/Design/Export.md`, `README.md`, this document.

## Status

- [x] Step 1 - manifest, plan and copy (code and tests; see `Docs/Design/Export.md`)
- [x] Step 2 - merging game list writer
- [x] Step 3 - BIOS
- [x] Step 4 - commands and dialogs
- [x] Step 5 - trial run and measurements (optional test `RealExportTests.cpp`; numbers in `Docs/Design/Export.md`; no defect found; the trial folder holds a complete export of 2 systems)
- [x] Step 6 - documentation (`Docs/Design/Export.md`, README; done 2026-12-27)
- [x] Exit (closed by the user 2026-12-27, see Outcome; the second destination was not reported): `Tools\Build.ps1 -Preset Win64-Debug -Test` passes here and in the library; the user has exported a project
  to a local folder, changed it, and updated the folder with Export New Data; the same project exported to a second
  destination. No export to a real device in this stage.

## Notes / Open questions

- Decided by the user (2026-12-26): destinations are folders only (D25); the trial folder (D26); BIOS data is read from
  the user's own material, nothing is shipped (D27).
- A look at one real Batocera share (read only): `bios/readme.txt` has 86 system headings and 471 lines with an MD5 and
  a `bios/...` path; 13 of the headings equal a `DisplayName` of the system table, so the mapping needs its own names.

## Step 1 and 2 decisions

Design: `Docs/Design/Export.md`. Code: `App/Src/Export/`, `App/Src/GameLists/GameListMerger*`; tests `Export*Tests.cpp`, `RomArtifactsTests.cpp`, `GameListMergerTests.cpp`.

- Names: `Browser/` already has `ExportPlan`, `ExportPlanItem`, `ExportResult` (the old preview); the new types are `ExportRunPlan`, `ExportRunPlanItem`, `ExportRunResult`. Decide in step 4 whether the old ones go.
- Pipeline: snapshot (main thread) -> gather (reads sources) -> plan (pure, takes an `ExportDestinationView`) -> execute (`GDWorkerPool`, one copy task per file, own reader per thread and source) -> finalize (removals, game lists, folder clean-up, manifest). `ExportService` runs it synchronously; `ExportPlanTask` and `ExportExecutor` are for the dialog.
- The manifest is the only authority for what may be replaced or removed; a damaged, newer or unsafe-path manifest stops the export. A started export records `pending` paths so that an interrupted one can be resumed (a file that is pending, unrecorded and identical to its source is adopted).
- Unchanged = same size and a modification time within 2 s (0 = unknown matches). No hashing in the plan ("hash when in doubt" is not done); `ExportOptions::verify` (default off) re-reads the copy and compares CRC-32/MD5/SHA-1.
- A file at the destination that is not in the manifest, or that changed since it was written, is a conflict: never replaced, reported. Nothing is removed while a source could not be read.
- Export New Data trusts the manifest for unchanged files (does not look at the destination); Export Data looks. MetadataOnly: media only; GamelistsOnly: lists only.
- Game lists are merged in the planner (the plan holds the merged text), identical text is kept (no rewrite), a changed one is written after a backup `gamelist.xml.retromanager.bak`. Device state kept by default. A malformed list is not overwritten and fails the export, but files still copy.
- Library: `XmlLoadOptions::keepComments` (comments were dropped by `XmlDocument`), with a test. `PlaylistParser::ParseGdi` added here (the old code had no track parsing for gdi/cue; both are new).
- `FileExtractor` now uses the shared `StagedFile` for its part-file name.
- Media are copied to the path the source had (not the old `media/<tag>/<romBase>.<ext>`).

Not done / for later steps: `Destination.LastExport` is not set (only `ExportRunResult::LastExportText`); `ExportPlanTask` cannot be cancelled during the gather; game list tags are matched in exact lower case; BIOS is a seam only (`ExportWanted::extra`, `ExportService::Plan(..., extra)`); scraped and mixed media (stages 6 to 9).

Measurements: see the end of `Docs/Design/Export.md`.

## Step 3 and 4 decisions

Design: `Docs/Design/Export.md` (BIOS, Commands and dialogs). Code: `App/Src/Bios/`, `App/Src/Export/ExportDestinationCheck*`, `ExportPlanReport*`, `App/Src/Views/RetroExport*`, `RetroDestination*`, `Views/Jobs/Export*Job*`.

- Console BIOS uses only the `UseForBios` sources and looks files up by name; the MD5 is not checked (a note says hashes were listed). A heading maps through the new optional `BiosListNames` in `Systems.json` (32 systems), then `DisplayName` and `Id`. The `CacheId` values are untouched.
- Arcade lookup tries the `UseForBios` sources first, then the ROM sources (the old tool had the share, then the ROM sources).
- New `GamesConfig.MameListXmlPath` (group Export); the Small test project gained that one line.
- The DAT reader's lexer is now `XmlTagScanner` with an `XmlTagHandler` interface, shared by the DAT and MAME readers; DAT behaviour and tests are unchanged.
- An unreadable BIOS source sets `sourceFailure`, so nothing is removed in that export.
- Export jobs always emit their finished signals (also cancelled), so the command's flow state resets. A cancelled run ends only when the executor has finished, so its result (and `LastExport`) are recorded.
- `ExportRunJob` has its own 4-thread `GDWorkerPool`. `ExportPlanTask` takes a cancel flag, so the gather is cancellable (closes the "not done" of step 1).
- `Cancel` is the plan dialog's default when the plan removes files, does not fit, or has a serious problem; notes and files missing in the source are not serious.
- `LastExport` is `GD_ATTR_READONLY` but `GDSetPropertyCommand` accepts it (tested: one undo step).
- The recorded UI output did not change: the Collection menu and the properties are not in the recordings (`HeadlessCheck` matches with no re-record).

Not done: a trial run against the real share (step 5); the browser's old `ExportPlan`/`ExportResult` types are still there; no png from `SaveScreenshot` (bmp, converted outside).

## Trial feedback (2026-12-27)

The user exported, set one game's `IsIncluded` off and ran Export New Data. The game's file was deleted, but the plan dialog showed only the line "1 file(s) written by an earlier export are no longer wanted and will be removed" and a table "Problems and files in the way (1)" whose one row was the note "no BIOS list entry ...". They expected to see the game that was going to be deleted, and a note counted as a problem was confusing. A second round (BIOS): BIOS messages are wanted only when an action is plausibly needed; additions matter less than changes to an existing install.

What changed (design in `Docs/Design/Export.md`, "Commands and dialogs" and "The manifest"):

- The manifest records the system and game of each file (optional fields, format version unchanged; an old manifest loads, shows the system of the path and no game, and is refreshed by the next export). `ExportWantedFile` and the plan items carry them too, from the gatherer and the BIOS planner.
- `ExportPlanReport` makes table rows (Action, Kind, System, Game, Path, Size, Detail) for removals, replacements, files in the way, problems, additions, game lists and notes; the dialog (`RetroExportPlanDialog`, 1280 x 680) shows them in a sortable table. Notes are rows of their own and are not problems.
- Additions: 25 or fewer are listed; more are totals per system, one for media and one for BIOS. Removals, replacements, conflicts and problems are always listed (2000 rows, the rest in the Output panel).
- The Output panel names the files an export removed (system, game, path; the first 200).
- BIOS: the "no BIOS list entry" note and the per-file "not in any source" rows are gone (the real list has no required marks and many alternatives, so a missing listed file is normal). One Output line per system with a list entry ("psx: 4 of 7 listed BIOS files found"). A `Missing BIOS` problem (serious) only when none of a system's listed files is found, and one per arcade dependency set that no source has. `MameListXmlPath` missing or unusable with arcade games included is one `BIOS setup` problem that is counted but not serious. No BIOS message when `ExportBios` is off or the mode has no BIOS.
- Tests: `ExportPlanReportTests`, `ExportManifestTests`, `ExportServiceTests`, `BiosExportTests`, `Ui/RetroExportCommandsTests`; screenshots `exportplan_remove` and `exportplan_many`.
- Follow-up: the trial destination was exported before owners were recorded, so a removal would have shown an empty Game column. `ExportSnapshot` now also lists the games that are not exported (system, name, ROM path), and the planner names a Remove or changed-and-kept file from them by the path of the game's ROM (other files of the game stay unnamed). Tested with an old-shape manifest, a game left out, a ghost file of no game, and the Output panel's "removed:" line.

## Outcome

Closed 2026-12-27 at the user's request. The user exported a project, excluded a game and ran Export New Data, reported what
the plan dialog lacked (see Trial feedback), and after the fix tested the dialog again: it shows the right information, and
they consider the process a large improvement over the BatoceraManager it replaces.

- Export to a folder: manifest at the destination, a plan shown before anything is written, copies under a temporary name,
  merged game lists with a backup, removal and replacement only of files the manifest lists (`Docs/Design/Export.md`).
- The plan dialog lists what will happen (removals, replacements, conflicts and problems always; additions one by one up to 25,
  then per system); the manifest records the system and game of each file.
- BIOS data is read from the user's own material (D27): console files from `bios/readme.txt`, arcade dependency sets from a
  MAME `-listxml` file. A BIOS message appears only when a system that has a list entry has none of its files, or an arcade set
  is missing.
- Tests at the last code change: Debug 4 of 4 here, 14 of 14 in the library at its last change, headless checks unchanged.

Not done or not verified:

- Not exercised on real data: media export (the trial project's games carry no media paths), BIOS export, arcade dependency
  sets (no real `-listxml` file was read). The user's report covers Export Data and Export New Data on one destination; a second
  destination was not reported.
- Undecided: imported media keeps the layout the source had (as built); the old tool renamed it to `media/<tag>/...`. The user
  has not said which they want.
- The "Missing BIOS" rule cannot tell that a system has some BIOS files but lacks the one an emulator needs; the Output panel's
  found-of-listed line is the only hint. Console BIOS files are matched by name; MD5 values are not checked.
- Copy verification by hash is an option in the code with no setting in the UI. Throughput to a network share is not measured.
- The plan dialog is not resizable and long detail text is cut off. The image browser's older export types still exist beside the
  new ones.
- No export to a real device (stage 9).
