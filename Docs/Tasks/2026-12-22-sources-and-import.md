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

### Step 3 - Game lists, folder scan and hashing (`App/Src/GameLists`, `App/Src/Import`, `App/Src/Hashing`)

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
- [x] Step 2 - reading sources (debug and release `Tools\Build.ps1 -Test` pass)
- [x] Step 3 - game lists, folder scan, hashing, ROM index (debug and release `Tools\Build.ps1 -Test` pass; design in `Docs/Design/Sources.md`)
- [x] Step 4 - import services (debug and release `Tools\Build.ps1 -Test` pass; design in `Docs/Design/Import.md`)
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

- Phases: snapshot on the main thread (`ImportSnapshotBuilder`), reading on `GDWorkerPool` workers (`ImportReader`: game list or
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
  sources as well. Not implemented; decide in step 5/6.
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
