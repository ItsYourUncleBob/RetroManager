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

- [ ] Step 1 - manifest, plan and copy
- [ ] Step 2 - merging game list writer
- [ ] Step 3 - BIOS
- [ ] Step 4 - commands and dialogs
- [ ] Step 5 - trial run and measurements
- [ ] Step 6 - documentation
- [ ] Exit: `Tools\Build.ps1 -Preset Win64-Debug -Test` passes here and in the library; the user has exported a project
  to a local folder, changed it, and updated the folder with Export New Data; the same project exported to a second
  destination. No export to a real device in this stage.

## Notes / Open questions

- Decided by the user (2026-12-26): destinations are folders only (D25); the trial folder (D26); BIOS data is read from
  the user's own material, nothing is shipped (D27).
- A look at one real Batocera share (read only): `bios/readme.txt` has 86 system headings and 471 lines with an MD5 and
  a `bios/...` path; 13 of the headings equal a `DisplayName` of the system table, so the mapping needs its own names.
