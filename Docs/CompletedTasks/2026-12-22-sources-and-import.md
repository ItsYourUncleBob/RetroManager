# Stage 3 - Sources, image browser and import

Plan: `Docs/PlanningDocs/RetroManagerPlan.md` section 8, stage 3, with sections 5.2, 5.6, 7.2 and 7.3. Old code (read only):
`BatoceraUtilsLib` and `BatoceraManager` in RetroTools; see `Docs/PlanningDocs/SourceSurvey.md` section 3.

## Goal

Point the project at `.img` files or folders and import all games for the project's systems. Exit: a new project with two sources
(an image and a folder) imports several systems; games appear with metadata and source media; the image can be browsed and files
extracted.

## Plan

### Step 1 - Library support (in GenericDataEditor)

Tracked in `../GenericDataEditor/Docs/CompletedTasks/2026-12-22-workers-images-xml.md`: XML wrapper, zip reading, CRC32 / MD5 / SHA1, worker pool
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

### Step 3 - Game lists, folder scan and hashing (`App/Src/GameLists`, `App/Src/Import`, `App/Src/Hashing`)

- `GameListReader` (from the old reader) on the library's XML wrapper; reads through the source interface, so it works for images and folders.
- Plain-folder scan: a ROM source folder is scanned (with or without a `gamelist.xml`, 2026-12-24; before that only without one) by that system's extensions from the system table.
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

### Step 7 - modal progress dialog for import and hash

The library's `GDEProgressDialog` (task `2026-12-22-workers-images-xml.md` there, Step 5) replaces the status-bar-only progress of the
import and hash commands: title = the command, status = the phase, Cancel button, all input blocked. The image browser's exports use it
too; the search index stays a status-bar job. Tests, a `progress.png` screenshot and the docs (`ImageBrowser.md`, `README.md`) follow.

## Status

- [x] Step 1 - library support (other repository; task `2026-12-22-workers-images-xml.md` there, all steps verified)
- [x] Step 2 - reading sources (debug and release `Tools\Build.ps1 -Test` pass)
- [x] Step 3 - game lists, folder scan, hashing, ROM index (debug and release `Tools\Build.ps1 -Test` pass; design in `Docs/Design/Sources.md`)
- [x] Step 4 - import services (debug and release `Tools\Build.ps1 -Test` pass; design in `Docs/Design/Import.md`)
- [x] Step 5 - image browser panel and commands (debug and release `Tools\Build.ps1 -Test` pass; headless check passes; panel and commands only exercised on the dummy video driver and in saved screenshots, not by a person)
- [x] Step 6 - documentation (`Docs/Design/Sources.md`, `Import.md`, `ImageBrowser.md`, `README.md`)
- [x] Step 7 - modal progress dialog for import and hash (library `GDEProgressDialog`; `RetroJobController`, exports; tests; docs; Debug and Release `Tools\Build.ps1 -Test`, headless check)
- [x] Exit: `Tools\Build.ps1 -Preset Win64-Debug -Test` passes here and in the library; the user has imported from an image and a folder
  (the user closed the stage on 2026-12-24)

## User trial

- 2026-12-24: the user browsed a real 256 GB Batocera image in the image browser and it responded in under a second ("significantly
  faster than what we had in the old version"). This is the first time the GPT and ext4 readers read an image that our own test
  writer did not make; until then that was unverified (see "Test image validation" below).
- 2026-12-24: Import Data worked for the folder source but took exactly one game per system from the disk image, whose `/roms/snes`
  holds 3,764 files. The image's game lists are stock, unscraped lists with one entry each, and the reader scanned a folder only when
  there was no `gamelist.xml`, so every ROM the list did not mention was invisible. Fixed (commit `df7cccd`; a read-only, in-memory run on the
  user's image then added 3,979 snes and 1,311 nes games in 0.46 s): a ROM source is scanned beside its list and uncovered ROMs are added as scanned entries; the
  summary notes "N ROM(s) from the game list, M more found by scanning the folder". Rules in `Docs/Design/Import.md`.
  Perf (Release, `--phase import --games 50000 --systems 25`, now with a ROM file per listed game and 10 % unlisted ones): read 0.25 s
  to 0.59 s, first import 1.23 s to 1.65 s (5,000 more games created), repeat import 0.37 s to 0.72 s.
- Not yet reported by the user (import from the image once the fix is checked, Prune on that image, Export File and Export Directory, Compute Hashes).

## Notes / Open questions

Asked of the user on 2026-12-22, with the answers given the same day:

1. How the folders of a plain ROM source are named. Answer: by the short system id (`snes`). No mapping is needed.
2. Whether writing `.retromanager/RomIndex.json` into a source folder is acceptable in normal use. Answer: yes.
3. Whether a disk image and a share folder are available on the development machine for the user's own manual trial at the end of the
   stage (tests never read a real collection). Answer: yes to both.
4. Whether WebP images need decoding in this stage. Answer: no WebP.

None of the answers changed code: each matches what was already built.

### Step 2 decisions (reading sources, `App/Src/Sources`)

Class map, old (`BatoceraUtilsLib`) to new (namespace `RetroManager`, target `RetroManagerCore`):

| Old | New |
|---|---|
| `ImageFile` (partition state, writing) | `ImageFile` (read-only, 64-bit offsets, mutex) + `ImageRegion` (a partition: checked, relative reads) |
| `GptTable`, `GptPartitionEntry`, `Guid` (read part) | `GptTable`, `GptPartition`, `Guid` (CRC checked, falls back to the backup header) |
| `Ext4Structs.h`, `Ext4Geometry` | `Ext4Structs.h`, `Ext4Geometry`, `Ext4InodeInfo`, `Ext4DirEntry`, `Ext4ExtentMap`, `Ext4PathResult` |
| `Ext4Reader` | `Ext4FileSystem` (inodes, directories, extents, file bytes) + `Ext4PathResolver` (paths and symbolic links) |
| `DeferredExt4ContentSource`, `InlineContentSource`, `LocalDiskFileContentSource` | `Ext4ContentSource`, `MemoryContentSource`, `LocalFileContentSource` behind `ContentSource` |
| `MemFileTree` | `MemFileTree` (a read-only snapshot built from any `FileSource`; no lazy placeholders other than a depth limit) |
| `BatoceraFileSource` | `FileSource` (+ `FileEntry`, `SharePath`, `ByteSink`, `CancelCheck`) |
| `BatoceraDiskImage` (read paths) | `DiskImage` |
| `BatoceraShareFiles` | `ShareFolder` |

Not ported: `Ext4Writer`, `BatoceraImageWriter`, `BatoceraEtcher`, `EtcherUtils`, `BatoceraWriteDest`, `ScratchDir`, the content sources that
write or scratch, `CopyFileInto`, the games-list discovery in the old classes (step 3 does it through `FileSource`). The old code never read
the FAT32 BOOT partition (it only copied it), so there is no FAT32 reader; `DiskImage::PartitionRegion` gives the raw bytes.

Threading rule: a source is opened once and is read-only. Every method of `FileSource`, `Ext4FileSystem`, `ContentSource`, `MemFileTree` and
`ImageFile` is const and may be called from any number of threads at once. Reads of one image file go through one file handle serialised by a
mutex, so threads share correctness, not speed; a worker that wants its own handle calls `DiskImage::Open` on the same path again (reads a
GPT, a superblock and the group table). A source must outlive the `ContentSource` objects it made. Tested with 8 threads on one image and on one file.

Behaviour decided:
- Group descriptor table: block 2 for 1 KB blocks, block 1 otherwise; `s_desc_size` (at least 64) with the 64bit feature, else 32.
- Symbolic links are followed inside the file system, relative and absolute; absolute ones are tried from the root after removing the
  mount point `/userdata` (where Batocera mounts SHARE). Nested depth limit 8, 40 links per lookup, a link met again while it is followed is a
  loop. A link that does not resolve is listed with `FileKind::Missing`, `isSymlink` and a `LinkState` (Broken, Loop, TooDeep); a missing path is
  not an Error. `".."` is resolved on the real path and stays at the root. Links to directories are shown but `MemFileTree` does not enter them.
- Errors: `std::expected<T, GenericData::Error>`; every read is checked against the partition and the file; the messages start with what was being
  read (`ext4 superblock`, `inode 12`, `directory inode 2`, ...). Sizes and block numbers from disk go through `CheckedMath`.
- File names are the raw bytes from the directory (UTF-8 in practice; the old code decoded them as Latin-1). Names with `/` or NUL are an Error.
- Whole-file reads are capped (`FileSource::ReadFile`, default 256 MiB, caller can change); larger files are streamed by `CopyFileTo` with a block
  size, a `ByteSink` and an optional `CancelCheck`.

Not supported (each gives an Error that says so): inodes without the extents flag (old ext2/ext3 block maps; the old reader read only the 12
direct blocks and silently stopped), compression, meta_bg, journal-device and encrypted file systems, inline data that continues in extended
attributes, inline directories, 4 KB-sector disks (GPT with 512-byte sectors only), checksums are not verified, FAT32 is not read. A folder source
follows operating-system links only; a Windows folder is not case sensitive, an ext4 image is.

Test image validation: neither WSL, `debugfs`, `e2fsck` nor 7-Zip is installed on the development machine (checked), so the image was not checked by an
independent tool. Instead the test writer spells out every field's byte offset from the kernel documentation, and `TestExt4WriterTests.cpp` asserts the
reader's structure offsets against the same numbers and the layout against literal block numbers. To validate once by hand when a Linux tool is
available: write a test image to disk and run `e2fsck -fn` and `debugfs -R "ls -l /roms/snes"` on the SHARE partition (the image has one
superblock and no backups, so `e2fsck` will note that).

### Step 3 decisions (game lists, scan, hashing, index)

Design: `Docs/Design/Sources.md`. Folders: `App/Src/GameLists` (reader), `App/Src/Import` (the scan; the import services of step 4 go here too),
`App/Src/Hashing` (hasher, batch, index). The library's `IReadSource`, `IByteSink`, `Crc32` and an atomic cancel flag replaced the local
`ContentSource`, `ByteSink`, `CancelCheck` and `Crc32` (the sources' `Read` is non-const; they are still safe from several threads).

- Game lists: `GameListReader` (`Load(FileSource, path)`, `LoadFile`, `LoadText`, `LoadBytes`) gives `GameListResult { list, problems }`.
  Values are kept as found; `GameListValues::NormalizeDate` is the date helper. Deviations from the old reader: tags are matched without
  regard to case; a missing name comes from the file name without its last extension (the old code cut at the first dot); `<folder>`
  entries are read into their own list; `yes`/`no` also count as booleans; the `source` attribute and `<provider><System>` are kept.
- Scan: `RomScanner::Scan(source, system, SystemFolderMap, options, cancel)`. Skip list: names starting with `.`; folders `media`, `images`,
  `videos`, `manuals`, `snap`, `wheel`, `marquee` and `downloaded_*` (any case); `gamelist.xml`; links to folders; depth limit 4.
  m3u/cue: a candidate `.m3u` hides the files it names; a candidate `.cue` hides the files of its `FILE` lines (so `.bin` only when `.cue` is
  in the list); a playlist that is not a candidate hides nothing. Folder-to-system mapping is only `SystemFolderMap` (system id today).
  Hidden is the dot rule only: `FileSource` carries no Windows hidden attribute.
- Hashing: zips with exactly one file entry (folders not counted) are hashed by the entry, streamed; everything else as the file; a damaged
  zip or entry falls back to the file with a `problem`. The old `.gz` unwrapping and the "ignore `.txt` entries" rule are not carried.
  `RomHashBatch` takes a `shared_ptr<const FileSource>`, one task per file, results on the main thread queue; it saves the index when it ends.
- Index: JSON array of entries keyed by the caller's path (the batch uses `<system id>/<relative path>`); location policy in `RomIndexLocation`
  (`mayWriteIntoSource` constructor parameter, default true). An existing index inside a source is not read when writing into sources is off.
  The "source id" is a string the caller supplies; it is made safe as a file name (other characters become `_`), so two ids that differ only
  in such characters would share a file: use ids made of letters, digits, `-` and `_`.
- Measured (Release): 20,000-game list 0.35 s, peak 162 MB; hashing 989 MB/s on 31 threads (131 MB/s on one); 5,000 small files 1.16 s cold
  and 0.003 s with the index.

### Step 4 decisions (import services, hash service)

Design and rules: `Docs/Design/Import.md`. Code: `App/Src/Import` (snapshot, read, plan, apply, runner, service), `App/Src/Hashing/HashGames*`.

- Phases: snapshot on the main thread (`ImportSnapshotBuilder`), reading on `GDWorkerPool` workers (`ImportReader`: game list and
  `RomScanner`, media as I/O), a pure `ImportPlanner::Plan` (creates, updates old to new, excludes, reasons), then `ImportApplier` on the
  main thread in ONE `GDTransaction` in slices of 100 ms (one undo step; an applier that is destroyed before Commit undoes itself).
  `ImportService::Run` is the synchronous core, `ImportRunner` the async one (progress signal, `Cancel`, result with `SummaryText()`).
- Wanted systems are the `RetroSystem`s of the project (all, or those of the request); an import never creates systems.
- Matching and skipping as the old code: ROM path, ScreenScraper id, game id, Cheevos hash (not all zeros), name key; first source wins;
  no description, `ar_sprg.zip`, no ROM path: skipped. Only non-empty fields overwrite; play state only on creation.
- Deliberate differences: fields whose `MetadataOrigins` is User or Scraped are never overwritten; a second entry of the same source
  that shares only an id or name with a claimed game becomes a new game (duplicate names import; the old code dropped them); scanned
  entries are exempt from the description rule; empty ROM path skipped; dates normalised; pattern sources resolve media for every known
  ROM path without a list; an import excludes, never deletes; name key is ASCII lower case; the relink-by-base-name check is I/O
  between two planning passes (`ImportPlan.relinkQueries`).
- Text metadata comes only from the claiming ROM source (old behaviour); the tooltip of `UseForMetaData` suggests text from metadata
  sources as well. Decided in step 6: the old behaviour stays and the tooltip now describes it.
- A second identical import plans nothing, runs no command, pushes no undo entry and leaves the document not dirty.
- Names with `/` and `:` (and `* ? " | < >`, leading/trailing spaces) and duplicate names import and survive save and load (tested); the
  library refused none.
- Hash service: `HashGamesService::Run` / `HashGamesRunner` ("hash games that have no hashes", system or project, `mayWriteIntoSource`
  default true, `RomIndex` at the `RomIndexLocation` choice, one transaction "Hash Games"). New read-only property `RetroGame.Sha1`
  (sample project files, `ProjectData.md` and `App/Tests/Expected/HeadlessEditor/MainWindow.txt` updated: the property sheet is one row taller).
- `ScraperSystem` / `ScraperGame` creation is NOT done here: it is left to stage 6.
- Fix found while measuring: checking that a media file exists with one `Stat` per file cost 16 s for 50,000 games; the resolver now
  answers from the cached directory listing (a `Stat` only when a name differs in case): 0.25 s.
- Measured (Release, Threadripper 3970X, `RetroManagerSourcesPerf --phase import`: 25 systems, 50,000 games, each with description,
  metadata, an image that exists and a video that does not, folder source, files just written):
  first import 2.2 s wall (read 0.25 s, plan 0.42 s, apply 1.5 s in slices; longest main-thread stall 0.125 s); repeat import 0.33 s
  (nothing applied, not dirty); save after the import 1.7 s; undo 2.8 s and redo 0.3 s (one library command, a single main-thread
  call); peak working set 2.1 GB after the first import (the generated 50,000-game model alone is ~0.9 GB loaded, 1.2 GB while building).
  Targets (first < 60 s, repeat < 15 s, no stall > 1 s in the import) are met; the undo stall of 2.8 s is the library removing 50,000 children.

### Step 5 decisions (commands, jobs and the image browser, `App/Src/Views`, `App/Src/Browser`)

- Menus. *Collection*: Import Data, Update Metadata, Import Game IDs Only, Compute Hashes, Browse Image... (after Add Systems and Hide
  Excluded). Context menu of a system: Import New Games, Prune Missing Games, Update Metadata, Compute Hashes. Context menu of a game:
  Update Metadata. Context menu of an image source: Browse Image.... No default shortcuts (the user binds them in the keymap).
- Scope. Update Metadata: the selected games, else the selected systems, else everything. Compute Hashes: the selected systems (or the systems
  of the selected games), else everything. The library's context-menu hook (`AddContextCommand`) offers a command for **one** selected item
  only, so several selected games can be updated through the Collection menu command only, not through the context menu.
- Prune Missing Games asks first (it excludes games: `IsIncluded` off, nothing is deleted, one undo brings them back). Import Data has no
  confirmation: the old tool had none (its `confirmReplaceCurrentProject` call is `#if 0`).
- Jobs: `RetroJobController` runs one import or hash job at a time. `ImportJob` / `HashGamesJob` wrap `ImportRunner` / `HashGamesRunner`
  (`RetroRunnerJob`: label is the command, then "command: phase"; progress and cancel reach the status bar through the library's job
  runner). `SummaryText()` goes to the log (Info; lines for problems, skipped and failed entries as Warning). All six service
  commands and the browser's search/export jobs are disabled while an import or hash job runs. The command enabled state follows
  `BusyChanged`. A cancel logs "the project was not changed" (the runners undo a half-applied transaction).
- Document closed or replaced while a job runs: the controller abandons the job at `DocumentClosing` (document still valid), the runner's
  destructor cancels its tasks and undoes a half apply. Tested for several loop positions.
- **Missing library hook:** while the *apply* phase of an import runs (it works in slices on the main loop, holding one open command
  transaction), a user edit or undo throws `std::logic_error` in the library (caught at the loop boundary and logged) instead of being
  refused or deferred. The library has no way to make the editor read-only or to lock the command stack for the duration. Reading and
  planning allow editing normally. Needed: something like `GDECommandStack::SetLocked(reason)` that Edit > Undo, the property panel and
  tree drag/drop respect (their enabled state), or a pause/queue for edits.
- Image browser: one closeable dock panel per image source (`Image: <name>`, id `ImageBrowser.<source id>`, opens as a tab next to
  Properties; Browse Image again shows the existing one); removed when the project closes. Partition bar from the GPT (name, type, size; minimum
  width; the share partition highlighted), an info line (file name, size, disk GUID, "primary header" or "backup header"), a lazy
  tree (one "Loading..." row per unlisted folder, listing on a worker when expanded, folders first then names without regard to case,
  size and modified columns), search, preview, Export File... and Export Directory.... An image that cannot be opened shows the error in the
  panel (and logs it).
- Search: the first search builds a `MemFileTree` on a worker (status-bar job with progress and cancel), later ones filter the in-memory
  tree on the main thread (ASCII case-insensitive substring over names, at most 2000 hits shown, a row says how many more).
- Preview: pictures by extension (png jpg jpeg bmp gif tga) through `GDImage::DecodeSource` on a worker, refused above 32 MiB or 16 M
  pixels and reduced to fit 1024 px; text by extension (xml txt cfg conf ini json nfo m3u cue md log csv lst sh): the first 4 KB (a
  NUL byte means binary, a cut character is dropped); everything else shows name, size, date, link target and link state. Results of a
  superseded preview are dropped by a serial number.
- Export: File writes `<name>.part` and renames when complete (removed on failure or cancel; an existing file is replaced only by a
  complete copy). Directory creates `<chosen folder>/<directory name>`, recursively, empty folders too; a link to a file is exported as the
  content it resolves to; links to folders, broken or looping links, special files and names that cannot be file names here (`\ : * ? "
  < > |`, control characters, trailing space or dot, `.`/`..`) are skipped and listed; a list or read failure is a failure entry. Both run
  on a worker with progress and cancel in the status bar and report counts in the log. The one refusal rule: the destination may not be inside the
  root of a `RetroFolderSource` of the project (a message and the log say which source); the image's own folder is allowed (an image is
  never written).
- The lambda of `ImportReader.cpp` is a private static member now. Lambdas still in other files (comparators in `ImportPlanner.cpp`,
  `ImportMediaResolver.cpp`, `FileSource.cpp`, `Ext4FileSystem.cpp`, `HashGamesRunner.cpp`) were left as they are (not asked).
- Headless recording (`App/Tests/Expected/HeadlessEditor/*.txt`) is unchanged: menus and the panel are not part of the two recorded windows,
  and no new recording was added (the panel settles only after worker threads, which is not deterministic in frames).
- Screenshots: `[screenshot]` cases in `RetroScreenshotTests.cpp` run only when the environment variable `RETRO_SHOT_DIR` names a
  folder (they write `browser.bmp` and `imported.bmp` there from made-up data in temporary folders); the command line cannot open a panel or run an import.

### Step 7 decisions (modal progress dialog)

The user's decision: "I generally use a modal dialog that shows progress and blocks all input in a case like that. I expect we will
have many long running tasks where we want to lock any input, not just make things read only. Scraping, exporting to device, etc. A
modal dialog with a progress bar and in many cases a cancel button is the solution I would choose"

- This **replaces the "missing library hook" note of Step 5** (the editor cannot be made read-only for the apply phase): there is no
  need for a locked command stack when no input reaches the window. The "an edit or undo during the apply phase throws and is
  logged" limit is gone; a test presses Undo, Redo, Save and Close shortcuts and the window's close request at several points of an
  import and checks that nothing happens and nothing is logged as an error.
- Import Data, Import New Games, Prune Missing Games (after its confirmation), Update Metadata, Import Game IDs Only and Compute Hashes
  run under the dialog (`RetroJobController::Adopt`, title = the command including its scope such as "Import New Games (snes)"). The job's
  label is now the phase alone ("Reading snes in Share Folder"; the command until the first phase), because the title names the command.
- Kept: the Output summary, one undo step per import, cancel leaves the project unchanged, one job at a time, the Prune confirmation.
- The `DocumentClosing` safety in the controller stays: with the dialog open the menus, shortcuts and the window's close button are
  blocked, but code can still close or replace the document (the tests do), and then the job must not outlive it.
- Image browser: **export file and export directory use the dialog** (long, user-started, write files). **The search index does not**: it
  starts by itself when the user types in the search field, so a modal dialog would swallow keystrokes in the middle of typing; it
  only reads the image and nothing in the project changes, and the tree shows a message while it runs. Folder listing and previews are
  short and stay as they were.

## Outcome

Closed by the user on 2026-12-24.

A project can name disk images and folders as sources. Import Data, Import New Games, Prune Missing Games, Update Metadata, Import
Game IDs Only and Compute Hashes run under a modal progress dialog with Cancel; an import is one undo step. A disk image can be
browsed (partitions, lazy tree, search, preview) and files or folders exported from it. A ROM source is scanned beside its game
list, so games no list mentions are imported with their file names.

On the user's data: a real 256 GB Batocera image browsed in under a second; the folder source imported about 1,570 games over two
systems; the image source at first gave one game per system (stock one-entry game lists), which the scan-beside-the-list fix cured.

Final checks: `Tools\Build.ps1 -Preset Win64-Debug -Test` 4 of 4 entries here and 14 of 14 in the library; `Tools\HeadlessCheck.ps1`
passed in both. Measured in Release with 50,000 made-up games over 25 systems: first import 1.65 s, repeat import 0.72 s, undo
0.10 s, peak memory during import 0.34 GB.

Carried forward:
- Not reported by the user: the import retried on the image after the fix, Prune, Export File, Export Directory, Compute Hashes,
  and the progress dialog in real use.
- Covering of scanned ROMs by list entries is case-sensitive; on a Windows folder a list entry whose case differs from the file
  name gives a second game.
- The ext4 reader does not support old block maps, compression, encryption, meta_bg, inline data, or 4K-sector and MBR-only
  images. The made-up test image was never checked by an independent tool.
- Hashes are stored but not yet matched against anything: offline identification (DAT files, libretro database) is stage 4 step 0,
  ScreenScraper by hash stage 6 (plan decisions D22 to D24).
- A drag in progress when the progress dialog opens loses its release event. Context-menu commands act on one selected item.
- Save of 50,000 games takes about 1.8 s and leaves about 100 MB more in use; not investigated.
- Comparator lambdas remain in `ImportPlanner.cpp`, `ImportMediaResolver.cpp`, `FileSource.cpp`, `Ext4FileSystem.cpp` and
  `HashGamesRunner.cpp`.
- Still open from stage 2: the systems after the first 39 and every extension list are unverified; machine paths in the planning
  documents are to be scrubbed before the repository goes public.
