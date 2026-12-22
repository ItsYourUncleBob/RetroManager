# Stage 3 - Sources, image browser and import

Plan: `Docs/PlanningDocs/RetroManagerPlan.md` section 8, stage 3, with sections 5.2, 5.6, 7.2 and 7.3. Old code (read only):
`BatoceraUtilsLib` and `BatoceraManager` in RetroTools; see `Docs/PlanningDocs/SourceSurvey.md` section 3.

## Goal

Point the project at `.img` files or folders and import all games for the project's systems. Exit: a new project with two sources
(an image and a folder) imports several systems; games appear with metadata and source media; the image can be browsed and files
extracted.

## Plan

### Step 1 - Library support (in GenericDataEditor)

Tracked in `../GenericDataEditor/Docs/Tasks/2026-12-22-workers-images-xml.md`: XML wrapper, zip reading, CRC32 / MD5 / SHA1, worker pool
and main-thread queue, several jobs at once, in-memory images and the thumbnail cache.

### Step 2 - Reading sources (`App/Src/Sources`, UI-free, no library UI)

Port from Qt types to `std`, reading only:

- `ImageFile` (random-access reads of a large file), `GptTable` (read), `Ext4Structs`, `Ext4Geometry`, `Ext4Reader`,
  `DeferredExt4ContentSource`, `MemFileTree`, `ContentSource`, `BatoceraDiskImage` (read paths), `BatoceraShareFiles`,
  `BatoceraFileSource` (one interface over an image and a folder). New names without "Batocera" where the class is not Batocera-specific.
- Fixes over the old code: the group-descriptor offset for 1 KB blocks; symbolic links are followed (within the same file system, with a
  depth limit) or reported, never silently skipped; every read is bounds-checked and a damaged image gives an `Error`, not a crash.
- Nothing here writes to a source. Image writing, building and etching are not ported.
- Tests: a miniature GPT + FAT32 + ext4 image built by test support code (a small ext4 writer kept under `App/Tests/Support`, made-up
  files only), with 1 KB and 4 KB block sizes, a symlink, a file with several extents, a deep folder; and a folder source in a temporary
  folder.

### Step 3 - Game lists, folder scan and hashing (`App/Src/GameLists`, `App/Src/Sources`)

- `GameListReader` (from the old reader) on the library's XML wrapper; reads through the source interface, so it works for images and folders.
- Plain-folder scan: a folder source without a `gamelist.xml` for a system is scanned by that system's extensions from the system table.
  Layouts `<root>/roms/<system>` and `<root>/<system>`; how other folder names map to systems is an open question below.
- Hashing: CRC32, MD5 and SHA1 of the file, or of the single entry of a zip with one entry; arcade systems are identified by set name and
  are not hashed. Runs on the worker pool with progress and cancel.
- `RomIndex`: `<source>/.retromanager/RomIndex.json` (relative path, size, modification time, hashes); a file is rehashed only when its
  size or time changed; when the source cannot be written the index is kept beside the project. Written atomically.

### Step 4 - Import services (`App/Src/Import`, UI-free, jobs per plan 7.2)

- Import Data, Import New Games, Prune Missing Games, Update Metadata, Import Game IDs Only, with the old matching order (ROM path,
  ScreenScraper id, game id, Cheevos hash, simplified name; first source wins) and media resolution (`ResolveMediaForGame`,
  `ResolveMediaByPattern`, media kinds, `ValidateMetaDataMaps`).
- A job snapshots the project on the main thread, workers read the sources, and the result is applied on the main thread in one
  transaction: one undo step per import. Changes go through the document; code that writes `IsIncluded` directly calls
  `GamesData::InvalidateIncludedCounts()`.
- Game names that contain `/` or `:` and duplicate names within a system must import (found in old projects; survey 3.5).
- A `ScraperSystem` / `ScraperGame` is created for each imported system and game (plan 5.3) if that is settled by then; otherwise it is
  left to stage 6 and noted here.
- Tests with made-up sources: each command, the matching rules, media resolution, undo and redo of an import, cancel, a 50,000-game
  synthetic import measured in Release.

### Step 5 - Image browser panel and commands (`App/Src/Views`)

- Panel opened from a `RetroImageSource` (from `BatoceraImageBrowser`, `DIInfoView`, `DriveBar`): partition bar, lazy tree, search, image
  preview through the library's in-memory images, Export File and Export Directory (to a folder the user picks; never into a source).
- Collection menu and context-menu commands for the imports, with progress in the status bar and cancel.
- UI tests on the dummy video driver and an extended headless recording.

### Step 6 - Documentation

`Docs/Design` (sources and image reading; import rules; the ROM index), `README.md`, `CLAUDE.md` if conventions change (by the user's
approval), this document.

## Status

- [ ] Step 1 - library support (other repository)
- [ ] Step 2 - reading sources
- [ ] Step 3 - game lists, folder scan, hashing, ROM index
- [ ] Step 4 - import services
- [ ] Step 5 - image browser panel and commands
- [ ] Step 6 - documentation
- [ ] Exit: `Tools\Build.ps1 -Preset Win64-Debug -Test` passes here and in the library; the user has imported from an image and a folder

## Notes / Open questions

Asked of the user on 2026-12-22 (answers to be recorded here):

1. How the folders of a plain ROM source are named: by system id (`snes`), or by other names that need a mapping.
2. Whether writing `.retromanager/RomIndex.json` into a source folder is acceptable in normal use, or the index should always sit beside
   the project.
3. Whether a disk image or share folder is available on the development machine for the user's own manual trial at the end of the stage
   (tests never read a real collection).
4. Whether WebP images occur in the sources' media and need decoding in this stage.
