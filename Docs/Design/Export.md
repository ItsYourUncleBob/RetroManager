# Export: manifest, plan, copy and the merging game list

Code: `App/Src/Export` (the export), `App/Src/GameLists/GameListMerger*` (the game list merge). All of it is in `RetroManagerCore`: no UI, no
writing into a source, never into a disk image (decision D25: a destination is a folder, local or a mapped share). Tests: `ExportManifestTests`,
`RomArtifactsTests`, `GameListMergerTests`, `ExportPlannerTests`, `ExportServiceTests` (support: `TestExportProject`, `TestMemoryDestination`).
This document covers steps 1 and 2 of the stage 5 task (`Docs/Tasks/2026-12-26-destinations-and-export.md`); the BIOS step, the commands and
dialogs come after it.

## Layout at the destination

```
<root>/roms/<system folder>/<ROM files, ROM sets>
<root>/roms/<system folder>/gamelist.xml            written by the merge
<root>/roms/<system folder>/gamelist.xml.retromanager.bak   the list that was there before the last change
<root>/roms/<system folder>/<media paths as the source had them, e.g. media/images/x.png, videos/x.mp4, manuals/x.pdf>
<root>/roms/<system folder>/<*.txt of the system's folder in the source>
<root>/bios/...                                     step 3
<root>/.retromanager/Manifest.json
```

The system folder is the item name of the `RetroSystem` (the same name the sources use). Everything below `<root>` that is not in the manifest is
the device's own: saves, notes, other systems' folders, `bios` files nobody exported. The destination folder must exist (a share that is not
mounted is an error, not a folder to create).

## The manifest

`<root>/.retromanager/Manifest.json`: `{"$format":"RetroManager.ExportManifest","$formatVersion":1,"application":"RetroManager","files":[...],"pending":[...]}`.
A file record is `{"path","size","time","role", optionally "system" and "game", and either "generated":true or "source","sourceId","share","sourceSize","sourceTime"}`:

| Field | Meaning |
|---|---|
| `path` | relative to the root, `/`, a clean path (`ExportPathRules::CleanRelative`) |
| `size`, `time` | what the file at the destination looked like right after it was written (seconds since 1970) |
| `role` | `rom` (the file a game's `<path>` names, or every file below a folder game), `artifact` (discs, tracks, the rest of a ROM set), `media`, `text`, `bios`, `gamelist`, `backup` |
| `source`, `sourceId`, `share`, `sourceSize`, `sourceTime` | the origin: the source's name and id in the project, the share path in it, the size and time the source file had when it was copied |
| `system`, `game` | what the file belongs to: the system's id and the game's name in the project (optional; the game is absent for a system's own files such as text files, game lists and the BIOS of a console; a BIOS file of an arcade set names the set as its game). Only shown to the user (the plan dialog and the Output panel); nothing decides on them |
| `originKind`, `originPath` | optional, for a file that is not in a source (a published picture): `cache` with the path below the scrape cache folder (`snes/Example Quest/BoxFront.png`, `/` separators, so the record survives a moved cache folder), or `file` with the absolute path of a file used where it is (a Pixelcade marquee, a local file, a static file), or `mix` with the tag (`MixTag`, a SHA-1 in hex) of the plan of a picture the export composed itself. The source fields of such a record are empty strings (an older reader takes it as a source file) and `sourceSize` / `sourceTime` are the picture's size and time (for `mix`: those of the file as written, not an estimate). A record without `originKind` is a source file. An unknown kind is an error |
| `generated` | the file was made by the export (a game list or its backup) |
| `pending` | the files of an export that was started and not finished (see "Interrupted exports") |

- Read: a manifest that does not exist is an empty one. One that exists and cannot be parsed, has another `$format`, a newer `$formatVersion`, an
  unknown role, or a path that is not clean (absolute, a drive, `..`, backslash, a character Windows cannot store, empty parts, `./`, inside
  `.retromanager`) is an **Error that stops the export before anything is written**; it is never guessed or repaired. This is what makes it impossible
  for a manifest to make an export delete something outside the root.
- Written atomically (`<name>.tmp`, then rename, by the library's `FileUtil::WriteTextFileAtomic`); a failed save leaves the old file. While files
  land it is saved every 500 files or 5 seconds (`ExportOptions`) and at the end.
- **Old manifests.** The format version stays 1: `originKind` / `originPath` are optional (an old manifest has none and every record is a source file, which behaves as before), `system` and `game` are optional, a manifest written before they existed loads as it is and works the same. Its records show their owner by this fallback order: the manifest's own `system` and `game`; then, for a file that is going away (a removal, or a changed file that is kept), the project's games that are not exported (`ExportSnapshot::notExported`: system folder, name and the clean ROM path of every game that is left out or in a system that is; two strings per game, no source reads), matched on `roms/<system>/<rom path>` with the case-insensitive key of destination paths, which names a game's own ROM only; then the system taken from the path (`roms/<system>/...`) and no game name. A disc, track, media file or a file of a game the project no longer has stays without a game name rather than get a wrong one. Files that are replaced or kept are named from the gatherer. When a file is kept and the plan knows its system and game, the record is refreshed when the next export saves the manifest (no file is rewritten for it; a plan with nothing to do does not start an export, so an old manifest is refreshed by the first export that has something to do).
- It is the only authority for "RetroManager wrote this": **only files in the manifest are ever replaced or removed.**

## What counts as unchanged

Times are whole seconds. Two modification times match when they differ by at most `ExportFileTimes::Tolerance` = 2 seconds (FAT stores 2-second steps,
some shares round, some file systems truncate); a time of 0 means "unknown" (a source that has none) and matches anything. The same rule is used for
the destination and for the source side. After a copy the destination file's time is set to the source's, so the two sides agree on any file system
that keeps times; where setting the time fails, the manifest records the time the file really has, and the next plan still finds it unchanged.

For a wanted file W (from a source) with the manifest record M and the destination file D:

| Situation | Action |
|---|---|
| D missing, no M | **add** |
| D is a folder | **conflict** (a folder is in the way) |
| no M, D exists | **conflict**: "already there and not written by RetroManager". Never replaced. Exception: D was marked pending by an interrupted export and has the size and time of W: **keep** and record it as ours |
| M, D missing | **add** (restored) |
| M, D has M's size and time (as written), W has the size and time M recorded for the source | **keep** |
| M, D as written, the source file changed (size or time) | **replace** |
| M, D as written, the file comes from another origin (another pick of a slot, another file, a source file now a cache file or the other way round) | **replace**, whatever the sizes and times ("another file is published now"). a record whose origin differs is never trusted as unchanged |
| M, D as written, a composed picture (origin kind `mix`) with another tag than M's | **replace** ("the mix or its pictures changed"), in both modes. The same tag is **keep** whatever sizes and times the sources have now: the tag already holds the identity (path, size, time) of every picture the mix draws |
| no M, D exists, a composed picture | **conflict**, as for any file: there is nothing to compare D with (no size or time of a source), so it is never "identical to the source". Exception: D was marked pending by an interrupted export: **replace** (it is composed again; the write is whole or not at all) |
| M, D is not as written (the user or the device changed it) | **conflict** (never replaced). Exception: D is identical to W (size and time): **keep**, the record is refreshed |
| M, not wanted any more, D as written | **remove** |
| M, not wanted any more, D gone | **forget** (the record is dropped) |
| M, not wanted any more, D changed since | **forget**: the file is kept, a "changed at the destination" problem is reported, and it is no longer tracked |

No hash is used in the plan (the plan reads no file contents, so it is fast on a share); size and modification time are the whole test. `ExportOptions::verify`
(default **off**) makes the copy read the written file back and compare CRC-32, MD5 and SHA-1 with those of the bytes read from the source; it costs
a second read of every copied byte and three hashes (see "Measurements"). The size of what was read is always checked against the plan. The option does not apply to a composed picture: there is
nothing it was copied from to compare the file with, so it is written without being read back.

Nothing is removed (or forgotten) while a source could not be opened or read (`ExportWanted::sourceFailure`): a missing image would otherwise look like
"every game is gone". The plan says so in a problem.

A wanted path that two different source files want, or two paths that differ only in case (a case-insensitive destination cannot hold both), are a
`DuplicateDestination` problem; the first is used. The same source file wanted by two games (a disc two playlists name) is one file.

## Modes

| Mode | Wanted files | May remove files of role |
|---|---|---|
| `Everything` (Export Data) | ROM sets and text files (if `ExportRoms`), media (if `ExportMedia`), BIOS (if `ExportBios`, step 3); game lists (if `ExportRoms`) | all of them (a role whose flag was turned off is "no longer wanted") |
| `MetadataOnly` | media (if `ExportMedia`); game lists (if `ExportRoms`) | media only |
| `GamelistsOnly` | game lists (if `ExportRoms`) | none |

There is one full export, Export Data (`Everything`): it compares every wanted file with the destination (a listing of the system folders is read once), so a file
the user deleted at the destination is put back and a changed source is replaced. A second, "trust the manifest" mode (Export New Data) existed once and was removed
(decision D30): Export Data does what it was for, and having one command is clearer. There is no option to rewrite everything: unchanged files are kept.

A game list is written when the destination takes ROMs (`ExportRoms`: "ROM files and game lists"), whatever the mode.

## ROM sets (`RomArtifacts`)

Ported from `BatoceraGame::CollectRomArtifacts` and the ROM loop of `BatoceraRomsExporter`. For a game, the sources are tried in this order: the source the
game was imported from, then the sources with `UseForRoms` in priority order; the first that holds the ROM supplies the **whole set** (the old exporter could mix
sources per file; here a set comes from one source). If none has the recorded path, `FileSource::FindFileByBaseName` finds the same name with another extension
(`Game.pbp` that is now `Game.chd`) as the old relink fallback did, and the game list entry gets the new path.

| ROM | Copied |
|---|---|
| system `daphne` | the `<name>.daphne` folder and `roms/<name>.zip` |
| `.scummvm` | the folder the id file is in (the id file alone when it is at the system's root) |
| `.m3u` | the playlist and the discs it names; a disc in another folder than the playlist brings **that folder whole**, as in the old exporter (never the system's folder or one above the playlist) |
| `.cue` | the sheet and the tracks of its `FILE` lines (**new**: the old code relied on the sibling folder), and the sibling folder |
| `.gdi` | the sheet and its tracks (**new**), and the sibling folder |
| a folder (a folder game such as `Game.ps3`) | the whole folder |
| anything else | the file, and a sibling folder named like it when there is one |

An entry that names something outside the system's folder is refused with a note (as the old exporter did). A disc a playlist names that is not in the source is a note,
not a failure. Everything is relative to the system's folder; files below a folder get the role of the ROM (`rom`) or `artifact`. The system's root `*.txt` files are
copied from the ROM sources (first source wins per name), role `text`. **Left out**: the old "empty folders and an empty `gamelist.xml` for every system that is not
in the project" (nothing is written for systems that are not exported), and the old copy of the whole SHARE tree (that belonged to image building).

## Media

The media a game carries from its source (`RetroGame`'s media paths and `CustomMediaPaths`, as the import stored them) are copied to the same path below the system's folder
(`roms/<system>/media/images/x.png`: "as the source had it"), when the destination has `ExportMedia`. Each is read from the source recorded for it
(`SourceFor...`), then from the sources with `UseForMetaData`; one that no source has is a `MissingInSource` problem (the first ten per system are listed) and is not written into the game list.
**Published media** (stage 9, scraped slots). When the destination has `ExportMedia`, every `ScraperGameMediaConfig` with an `OutputTag` that applies to the game's system and resolves to a
file, as `ScrapedSlotResolver` resolves it for the Media tab (the slot's own node, else a system image or static file fallback), is published at
`roms/<system>/media/<tag>/<media name>.<ext>` and named in the game list as `<tag>./media/<tag>/<media name>.<ext>`. The extension is the file's own. Mix sources and system media are not published.

- **Media name** (`MediaName::Of`): the ROM path below the system folder without its last extension, subfolders kept, `/` separators (`./sub/Game (USA).zip` is `sub/Game (USA)`), so one ROM
  name in two subfolders gives two media names. Every part must be a plain file name (`ExportNames::IsSafe`).
- **Where it is computed.** `ExportSnapshotBuilder` on the main thread, through `ExportPublishList::Fill` and a `ScrapedSlotResolver` with a cached `MediaFileCheck`: per game
  `ExportGameSnapshot::mediaName` and `published` (tag, slot name, absolute file, origin kind and identity: plain values). The worker (`ExportGatherer`) reads the size and time of each file, so a file
  that vanished since is reported (`MissingInSource`, ten per system) and not published.
- **Origins.** A published file is `cache` (below the project's scrape cache folder), `file` (anywhere else, used in place) or `mix` (composed by the export, below). The copy reads it through a folder source of its own folder, with the same
  atomic copier, verify option and time setting as any file; the manifest records the origin (see the manifest table). Only the individual files are looked at: the cache folder is never listed.
- **Precedence.** A published file for a tag replaces the source's own medium for the same tag for that game (the source's file is then neither wanted nor written); a tag nothing publishes keeps the
  source's medium. A slot that stops publishing (its tag emptied, its file gone) is a removal through the manifest like any other; its tag is dropped from the game list by the rule for removed
  media, or takes the source's medium again when there is one.
- **Problems** (in the snapshot, before anything is written): two configurations with one `OutputTag` for a system (case-insensitive; the media slots of the configuration come first, then the output
  tags of mix configurations, which will publish into the same tags) are `DuplicateDestination`, serious, and the first publishes; an output tag or media name that cannot be used is `InvalidPath`; two
  included games of a system with one media name are `DuplicateDestination` and the first one publishes; a slot whose node records a file that is not on disk is `MissingInSource` and counts as
  empty (ten lines per system, then a count).
- **Mixes** (D29). Every `ScraperGameMixConfig` of the system with a usable `OutputTag` (no tag: it only feeds another mix) and a complete layout for the game publishes a **composed** picture
  `roms/<system>/media/<tag>/<media name>.png`, named in the game list like any published file. The snapshot (main thread, `ExportPublishList` with a `MixPlanBuilder` that shares the file check
  of the resolver) builds the plan exactly as the Media tab's mix cell does (the plan of the scraped game, or of the game alone when it was never scraped), computes its `MixTag` (the origin
  identity) and keeps a copy of the **active level only** in `ExportPublishedMedia::plan` (a `shared_ptr<const MixPlan>`; the compositor draws only that level, and the tag was made from the whole plan
  first). A game that has no complete layout publishes nothing for that mix (the source's medium for the tag stays); they are counted, one `Note` per system and mix ("N game(s) have no complete
  layout for <mix>; nothing is published for them"), not listed. A configuration without a Mix is one `Note`; an output tag that cannot be a folder name is `InvalidPath`. Of two configurations with
  one tag the first publishes (media slots before mixes): the mix that loses publishes nothing.
- **Composing** (`ExportComposedMedia`). Nothing is read from a source: the copy task composes the picture on the worker (`MixCompositor::Compose`), encodes a PNG (`GDPngEncoder`) and writes it as any
  file is written: a part file beside the target, renamed at the end; an Add never replaces a file that appeared meanwhile (`Conflict`); a cancel leaves no part file. A picture that cannot be composed
  or encoded (a source picture that cannot be decoded, a layer without a file) is an `ExportFailure` for that file and the run goes on with the others; the result is failed. The manifest records the
  real size and time of the file as written and the tag. Two machines with different cache folders have different tags (the tag holds the source files' paths), so the first export from another
  machine composes the pictures again once.
- **Size.** The real size is known only when the picture is composed, so the wanted file and the plan item carry an **estimate**: canvas width x height x 2 bytes (about half of the uncompressed RGBA, which
  is what a PNG of artwork comes to; it errs high so that the free-space check is careful), with `sizeEstimated` set (`ExportRunPlanItem::sizeEstimated`). `ExportRunPlan::bytesToCopy` includes it,
  `composedToCopy` counts the pictures to compose and `bytesEstimated` is the part of `bytesToCopy` that is estimated (the UI says "about" when it is not 0). The progress counts the estimate of a
  composed file when it is done or has failed, so the bytes done never pass the total whatever the real size; `ExportRunResult::bytesCopied` has the real size.

**Differences from the old exporter**: it renamed every medium to `media/<tag>/<romBase>.<ext>` (`videos/` and `manuals/` for those two), which made two ROMs of one name in two
subfolders overwrite each other; here a media name keeps the subfolders. Scraped media of slots with an output tag are published the same way; the media a source carries for a tag nothing
publishes keep the source's own layout. The old tool synthesised marquees and wheels; mixes replace that (stage 8).

## The plan (`ExportPlanner`) and the execution

```
snapshot (main thread)  ->  gather (reads the sources)  ->  plan (pure)  ->  execute (workers)  ->  result (main thread)
ExportSnapshotBuilder       ExportGatherer                ExportPlanner      ExportExecutor
```

- `ExportSnapshotBuilder::Build(document, ExportRequest{destination, mode}, table)`: the destination's settings, the sources (the import's `ImportSourceInfo`) and every included
  system with at least one included game, with its included games (`ImportGameValues` plus `MakeFavorite` / `MakeKidGame`). Plain values.
- `ExportGatherer::Gather`: per game the ROM set, the media that a source has (size and modification time from the source's listing) and the system's text files. Per system and source a
  `MemFileTree` of the system's folder is read once.
- `ExportPlanner::Plan(snapshot, wanted, manifest, view)`: the items (one per file: add, replace, keep, remove, forget or conflict, with size and reason), the game list work (the **merged text is
  computed here**, so the plan shows what will be written), problems and totals. `ExportDestinationView` is what it may ask about the destination (what is at a path; the text of a game list);
  `ExportFolderView` is the disk, with `Preload` listing `roms/<system>` of every system in play (and every system the manifest knows) once; `Everything` and `MetadataOnly` preload, `GamelistsOnly`
  stats. Extra wanted files from other producers (BIOS) are passed to `ExportPlanBuilder::Build` / `ExportService::Plan` as `ExportWantedFile` records; the planner treats them like any other.
- `ExportPlanBuilder::Build(snapshot, extra, cancel)` does manifest + gather + listing + plan on the calling thread; `ExportPlanTask` runs it on a worker.
- `ExportExecutor(pool, plan, options)`: `Start`, `Cancel`, signals `ProgressChanged(ExportProgress)` and `Finished(ExportRunResult)`, all on the main thread.
  - Start checks the root, applies the "adopt" items to the manifest, writes the `pending` list (the files about to be copied) into the manifest, saves it, and submits one `ExportCopyTask` per Add/Replace in order of
    source and path (reads from an image go forward through the directories).
  - Copying: `ExportFileCopier` (the same mechanism as the image tool's `FileExtractor`: `StagedFile` names `<name>.part-<random>`, `ExportFileSink`, `ExtractSink`; one temporary name, size check,
    optional verify, set the modification time, rename): the bytes go to the part file in 4 MB blocks, the size must be the planned one, the time is set to the source's, then the part file is renamed over the target (an Add
    that finds a file by then does not replace it). Any failure or cancel deletes the part file; an old file is untouched until the rename.
  - **Threads**: one task per file on the pool; the service's pool has `ExportService::WorkerCount` = 4 threads. Each thread opens its **own reader** of each source it needs
    (`ExportExecutorState::SourceForThisThread`), so an image is read by several threads without sharing a file handle. Four is a compromise between a mapped share (more parallel
    requests help) and a spinning disk (they hurt); the count of the pool is the caller's.
  - As each file is delivered the manifest gets its record, progress is emitted and the manifest is saved when due.
  - Finishing (`ExportFinalizeTask`, one task): removals (each re-checked: still a regular file of the recorded size and time; otherwise it is kept and forgotten with a problem), `Forget` items, game lists, deleting folders that
    became empty (never the root, `roms` or `bios`; only empty ones), the manifest (pending cleared when every copy ran) saved.
  - Cancel: running copies stop at the next block and delete their part files, queued ones do not run, **no removal and no game list is done**, the manifest is saved with what was copied; the result is `cancelled`.
  - Failures: each one is an `ExportFailure{path, message}` in the result (a source that cannot be opened or read, a destination that cannot be written, a game list that could not be written); the other files go on and the result is `failed`.
- `ExportRunResult`: counts (added, replaced, kept, removed, forgotten, conflicts), bytes, game lists written and kept, entries added / updated / removed, failures, the plan's problems, seconds; `SummaryText()`;
  `LastExportText(now)` is the one line for `Destination.LastExport` ("2026-12-26 14:30 Export Data: copied 7 file(s) (3.2 GB), ...").
- `ExportService` (synchronous, for tests and tools): `Plan(document, request, table, extra)`, `Execute(plan, options, cancel)`, `Run(...)`. The shape for the dialog of step 4 is: plan, show `plan.SummaryText()` and
  `plan.problems`, then `Execute` / `ExportExecutor` on **the same plan object**.

### Interrupted exports

Before the first copy the manifest is saved with the paths about to be written as `pending`. If the program dies, a file may be at the destination (complete: it is renamed into place only when finished) without a record. The next plan
finds a file that is not recorded, is listed `pending`, and has the size and time of its source: that is the interrupted export's work and is taken as ours (kept, recorded). Anything else not in the manifest is a conflict. A cancelled export
keeps the `pending` list; a finished one clears it.

## The game list merge (`GameListMerger`)

`<root>/roms/<system>/gamelist.xml` is **merged**, never regenerated (D11). The existing file is read with the library's `XmlDocument` and kept as a document (`XmlLoadOptions::keepComments` is new in the library: comments are kept,
in place). Elements that RetroManager does not own, attributes, comments and the order of the entries survive. The file is written with the library's formatting (UTF-8, `<?xml version="1.0" encoding="UTF-8"?>`, two-space indent, LF), so the first
merge into a file written by a front end re-indents it (and gives the user a backup); **the output is stable**: merging the same input into its own output changes nothing, and the planner compares the merged text with the file's and plans **keep**
when they are equal, so a second export rewrites nothing.

- Entries are found by `<path>` after the import's normalisation: `\` becomes `/`, a leading `./` or `/` is dropped, case is significant. The first entry of a path wins.
- A project game with no entry gets a new `<game>` appended at the end. A game whose ROM is in no source is given an entry only when the destination already has the ROM (so an entry never points at nothing).
- Elements the project **owns** and sets from its values, when the value is not empty / 0: `name`, `desc`, `rating` (shortest round-trip number text, e.g. `0.8`), `releasedate`, `developer`, `publisher`, `genre`, `genreid`, `players`, `lang`, `region`, `mode`, `family`,
  `arcadesystemname`, `sortname` (**the old exporter lost it**), `tags`, `id` (ScreenScraper id), `crc32`, `md5`, `cheevosHash`, `cheevosId`, and, when the destination has `ExportMedia`, one element per medium that a source has (`image`, `thumbnail`, `marquee`, ... `video`, `manual`, and custom tags), with `./` and the path.
  A value the project leaves empty never blanks an element the destination has (the old writer regenerated everything and simply omitted empty values). The `id` attribute of `<game>` is set when absent and the project has one.
  Not written: `sha1`, `hash` (the old writer did not either).
- **Device state** `favorite`, `hidden`, `kidgame`, `playcount`, `lastplayed`, `gametime`, `multidisk`: on an existing entry with `KeepDeviceState` (default) they are not touched (the device wins on favourite and kid game, D11; a project that says
  `MakeKidGame` where the device has no `<kidgame>` does not change the device). On an entry new to the destination the project's values are written: `favorite` = `MakeFavorite`, `kidgame` = `MakeKidGame`, `hidden`, `playcount`, `lastplayed`, `gametime`, `multidisk` from
  the game. With `KeepDeviceState` off, the same project values are written on existing entries too, and an element whose project value is false / 0 / empty is removed. Booleans are written as `true` and omitted when false, as the old writer did.
- Entries and tags of **files an earlier export wrote and that are gone** (the manifest's removed ROM files, folders of folder games, media) are removed: an entry whose path is a removed `rom` file (or a folder with one below it) and that no project game claims; a tag whose path is a removed file. Every other entry (the device's own games, `<folder>` entries, anything RetroManager did not write) stays.
  A removed file that was kept because it changed is not "gone": its entry stays.
- A game list that exists and is not well-formed XML, or whose root is not `<gameList>`, is **not overwritten**: a `GameListUnreadable` problem (marked as a failure) says why, the export of that system's files goes on, and the result is `failed`.
- Writing: the list that is there is first **copied to `gamelist.xml.retromanager.bak`** (one backup, replaced by the next change; a different name, `...bak2`, only when the name is taken by a file the manifest does not know; the name differs from the `gamelist.xml.bak` that
  front ends write themselves), then the new text is written to a part file and renamed over the list. The executor writes only when the file is still the size and time the plan saw (otherwise the list is not written and the failure says so). The list and the backup are recorded in the manifest (`gamelist`,
  `backup`, `generated`); a list that was not written (identical) is not touched.
- A system the project no longer exports but an earlier export wrote files for is still visited, so that its entries for removed files go; the list itself stays (it may hold the device's own entries).

Tags are matched by exact (lower-case) name when merging; the reader of the import is case-insensitive. A device list that writes `<Name>` would get a second `<name>`; none of the front ends does.

## BIOS (D27)

Nothing is shipped: the lists come from the user's own material at run time. Planning is `BiosPlanner` (`App/Src/Bios/`); `ExportPlanBuilder` calls it after the gather when the destination has `ExportBios` and the mode is Everything. Its files go in as `wanted.extra` with the role `Bios` and follow the manifest rules of every other file (replace and remove only for manifest files, conflicts reported, no removal after a source failure).

### Console BIOS: `bios/readme.txt`

- Read from every source marked `UseForBios`, in order (`BiosListReader`, at most 8 MB; a BOM, CRLF and trailing spaces are accepted). A heading line starts a system; a line with a 32-digit MD5 and a path, or an indented path, is a file; a blank line ends the system. The first list that has a heading wins (`BiosList::MergeFrom`).
- A heading maps to a system by the optional `BiosListNames` of `Systems.json`, then by `DisplayName` or `Id` (`RetroSystemTable::FindByBiosListHeading`, trimmed and case-insensitive). 32 of the 67 systems have list names.
- Only systems that have games in the project are planned. A listed file is looked up by name in the `UseForBios` sources in order and wanted at `<root>/<same path>` (only paths under `bios/`; others are ignored with one note). The MD5 is not checked and not mentioned.
- The real list has no required/optional marks; a system names 1 to 36 files, many of them regional or per-emulator alternatives, and a path can repeat with several MD5 values. So **a listed file that no source has is normal and is not reported.**
- Per system with games and a heading that has files, the plan keeps a count of distinct listed files and how many a source has (`ExportBiosCount`); the Output panel gets one line per system when the plan is made ("psx: 4 of 7 listed BIOS files found"). **Only when none is found** is there one problem, kind `Missing BIOS` (serious: Cancel becomes the default). A system with no heading in any list says nothing at all.
- Notes: no source is marked `UseForBios`, or no source has a list. Both are one note, only when a system that is not an arcade one is exported, and nothing at all when `ExportBios` is off or the mode does not export BIOS (the planner is not run then). A list that could not be read also stops removals.

### Arcade dependencies: `MameListXmlPath`, `FbneoListPath`

- The new `GamesConfig` setting (group Export) is the output of `mame -listxml`. `MameDependencyReader` streams it with the XML tokenizer that the DAT reader uses (`XmlTagScanner`, extracted from `DatXmlReader`; memory does not grow with the file) and keeps, per machine, `isbios`, `isdevice`, `runnable`, `romof`, the ROMs and disks that are not marked nodump and the ROM-bearing `device_ref`s. The result is cached per path, size and time (the last two lists). Import uses the same reader and cache to tell BIOS, device and parent sets from games (`Import.md`, "Games and additional files").
- The `GamesConfig` setting `FbneoListPath` (group Export) is FBNeo's arcade list, the Logiqx XML DAT that comes with FBNeo (`<game name cloneof romof isbios>` with `<rom>` children; `<machine>` is accepted too). The same reader reads it; in a `<datafile>` an entry without `romof` takes its parent from `cloneof`. For the systems `fbneo` and `neogeo` (`ArcadeLists`) a set is looked up in FBNeo's list first and then in MAME's, at every step of the walk to parents; `mame` uses MAME's list only. A project that leaves the setting empty behaves as before. The note that a DAT has no device references is not repeated for FBNeo's list.
- With `FbneoListPath` set, a set (`.zip`, `.7z`) of an included game that no list of its system knows gets one note per system (how many, and the first three names; not serious): no parent or BIOS set can be found for it.
- `MameDependencies::Closure(machine)` is the set of parent, BIOS and device sets (an iterative walk, in the order of the old exporter); `BiosHasDisk` decides whether a BIOS set's CHD folder is copied.
- Planning is a port of section C of the old exporter. The machine is the lower-cased base name of the ROM. System `mame` goes to `bios/mame` with devices; `fbneo` and `neogeo` go to `bios/fbneo` without devices. For each set, per source (the `UseForBios` sources first, then the ROM sources): `/<target>/<set>.zip|.7z`, then `/bios/<set>.zip|.7z`, then an index of the system's folder (archives by stem, folders by name, media folders skipped, depth 12). Only a BIOS set that has a disk gets its CHD folder, whole.
- A dependency set that an included game needs and no source has is one `Missing BIOS` problem per set (system, the first game that needs it, how many games need it); serious. With no arcade games included nothing is said.
- Without either setting there is one problem of kind `BIOS setup` and no dependency sets (the games still export). With FBNeo's list alone, `fbneo` and `neogeo` work and that problem names the `mame` system alone, when it has games. A list that cannot be read is one `BIOS setup` problem that says what is left without it. It is counted with the problems, so it is clearly visible, but it is not serious: it does not make Cancel the default.

## Commands and dialogs

Three commands, in the Export submenu of the Collection menu and in the context menu of a `Destination`, no default chords: Export Data (Everything), Export Metadata Only, Export Gamelists. They act on the selected `Destination`; with none selected on the only one; with several a picker asks. Disabled without a project, without a `Destination` and while a job runs. Code: `Views/RetroExportCommands`, `RetroExportPlanDialog`, `RetroDestinationPickerDialog`, `Views/Jobs/ExportPlanJob` and `ExportRunJob`; the logic that needs no window is `ExportDestinationCheck` and `ExportPlanReport` in `Export/`.

Flow:

1. **Check.** `RootPath` must be set, exist and be a folder (it is never created); it may not be the project folder, inside a folder source or contain one (a case-insensitive comparison on Windows). A problem is shown in a message dialog that names the destination and nothing starts.
2. **Plan** under the modal progress dialog. Cancel stops the gather too (`ExportPlanTask` takes a cancel flag). The job (`ExportPlanJob`) has two phases. First the **snapshot of the project** (`ExportSnapshotBuilder::Build`), which reads the model and so runs on the main thread: about 0.7 s for 5,000 games with a marquee mix in Release, several seconds in Debug (see the measurements). The progress dialog is up with the label "Reading the project..." from the start: the job's first step does nothing but return, so that the dialog is painted, and the snapshot is built in the second step (a snapshot that cannot be made, such as a destination that is not in the project, ends the job with the reason, shown in a message dialog; a Cancel before it ends the job at once). Then the sources and the destination are read on a worker ("Reading the sources and the destination"). No model read moved to a worker.
3. **Plan dialog.** Summary lines on top: destination, root, mode; add/replace/remove/keep with sizes for ROMs, media and BIOS; game lists; bytes to write against the free space (a warning when it does not fit). Then a headline and **one table of what will happen** (`ExportPlanReport` makes the rows, `RetroExportPlanTableModel` shows them; click a header to sort): Action (`Remove`, `Replace`, `Conflict`, `Problem`, `Add`, `Note`), Kind, System, Game, Path (relative to the root), Size and Detail (the reason). The order is removals, replacements, files in the way, problems, additions, notes; within a group by system, game and path. Files that are kept are counted in the lines and have no row. A game list to write is a row (Add or Replace, with the entries added, updated and removed in the detail), so Export Gamelists lists the lists. The game and system come from the manifest (removals) or from the gatherer (additions); a record from an old manifest shows the system of its path and no game.
   - **Media lines.** When part of the bytes is an estimate (the pictures a mix composes, whose real size is known only when they are written) the sizes that include it say "about": "Media: add 120 (about 3.2 GB), ...", "To write: about 3.2 GB" and the free-space warning. Further, when the plan has any, a line "Published media: N file(s) from the scrape, M mix picture(s) composed by the export" (the scraped slots and the files used in place, and the pictures the export composes; a part that is 0 is left out). The row of a composed picture has the Kind "mix picture", an "about" size and, for an Add, the detail "composed from the mix" (a Replace gives its reason, "the mix or its pictures changed"); with more than 25 additions the one row for the media says how many of its files are mix pictures composed by the export. The Output panel gets the same sizes in its plan line, and after the run the real ones ("copied 5 file(s) (1.3 MB)"); a picture that cannot be composed is listed with the other failures ("failed: ...: the picture cannot be composed ..."). The verify option of the export does not apply to mix pictures (there is nothing to compare them with), and the dialog has no such option.
   - **Notes are not problems.** The headline "Problems and files in the way (K)" counts only conflicts and problems (K is the number of rows with the action Conflict or Problem); with none it says "No problems"; notes are listed last and counted separately ("; 1 note(s) at the end of the list"). A note never makes Cancel the default.
   - **Additions** matter less than changes to what is already installed. Up to 25 added files are listed one by one. Above that they are shown as totals, never as thousands of rows: one `Add` row per system for its ROMs (Path "N files", Size the total), one for the media and one for the BIOS files. A row's count is in its text, and the headline counts are those of the files, not of the rows.
   - **Removals, replacements, conflicts and problems** are always listed, up to 2000 rows; if there are more the dialog says how many are not listed and the Output panel gets all of them when the plan is made.
   - Buttons Export and Cancel; Cancel is the default when the plan removes files, does not fit, or has a serious problem (conflict, changed or unreadable file, failed source, invalid path, a `Missing BIOS`; notes, `BIOS setup` and files missing in the source are not serious). An empty plan says "Nothing to do" and has only Close (with its notes if there are any). Nothing is written before Export. The table is virtual: 50,000 rows are no problem for the view (see the measurements).
4. **Run** of the same plan object under the progress dialog (files and KB done, current file). Cancel stops at file level: no part file, the files copied so far are in the manifest, nothing is removed and no game list is written.
5. **Afterwards:** the summary, **the files that were removed** (path, system and game; the first 200 and a count of the rest) and every failure and problem (the first 200) go to the Output panel, the status bar shows the summary, and `Destination.LastExport` is set through the command stack (one undo step, also after a failed or cancelled export). The export itself is files on disk and is not undone.

Tests: `App/Tests/Ui/RetroExportCommandsTests.cpp` (each command end to end, Cancel everywhere, validation, picker, disabled states, BIOS), `RetroExportMediaTests.cpp` (a scraped slot and a marquee mix end to end: the dialog's lines and rows, the files, the game list, the Output panel, a second export, a changed layer, a duplicate tag, a note, the wait for the snapshot), `ExportDestinationCheckTests`, `ExportPlanReportTests`. Screenshots: `RetroExportScreenshotTests.cpp` (`RETRO_SHOT_DIR`).

## Safety rules (all tested)

- Only temporary folders in tests; nothing writes to a source or into an image.
- Replace and remove only for manifest files, only when the destination file is still as written; everything else at the destination is left alone and reported.
- A manifest that is damaged or newer, or a destination folder that is not there, stops the export before anything is written.
- Atomic everywhere: part file then rename for files, game lists and the manifest.
- No removal while a source could not be read.
- Cancel and failures never leave a part file.

## Differences from the old tool

| Old (BatoceraManager) | Here |
|---|---|
| Export Data deleted the contents of `<root>/roms` | nothing is deleted that the manifest does not list, and only when still as written |
| Export New Data compared by size and deleted everything under `roms` it had not written in that run | there is one Export Data, which is what Export New Data was for: it writes what is new or changed (size and modification time), keeps the rest and removes only manifest files |
| `gamelist.xml` regenerated, device play state overwritten | merged; device state kept; unknown elements, comments, order and the device's own entries kept; backup |
| `SortName` lost | written |
| copy failures ignored | recorded per file; the result is failed |
| cancel only between systems | at the next block of any file; no partial file |
| media renamed to `media/<tag>/<romBase>.<ext>`, marquees / wheels synthesised | scraped slots with an output tag are published as `media/<tag>/<media name>.<ext>` (subfolders kept); other source media keep the source's layout; mixes replace the synthesis |
| empty folders and an empty list for every system that is not exported | not done |
| a ROM set could mix sources | a set comes from the source that has the ROM |
| BIOS lists from tab-separated data files of the tool | read from the user's own `bios/readme.txt` and `mame -listxml`; nothing shipped; by name only, MD5 not checked |
| arcade dependency lookup in the share and the ROM sources | the same rules; the `UseForBios` sources come first |
| `.cue` tracks via the sibling folder only | the tracks are named and copied; `.gdi` too |

## Measurements

Release, this machine (local SSD, a folder source and destination; `RETRO_PERF=1 RetroManagerTests -tc="plan time*,copy speed*"`):

| What | Time |
|---|---|
| plan, 5,000 games (10,000 files), empty destination, merged game list of 757 KB included | 0.030 s |
| plan, nothing changed, Export Data (in-memory destination) | 0.045 s |
| export of 32 files, 256 MB, 4 workers, verify off | 0.18 s (about 1.4 GB/s, from the file cache) |
| the same with verify on (re-read, CRC-32 + MD5 + SHA-1) | 1.17 s (about 220 MB/s) |

The snapshot (main thread, `RETRO_PERF=1 RetroManagerTests -tc="snapshot time*"`) for 5,000 games: with 6 published slots each (30,000 files) 0.19 s in Release; with one marquee mix of three layers
(5,000 composed pictures: a plan, a file identity per layer and a tag for each game) 0.69 s in Release (2.98 s in Debug), of which the plan building dominates (about 145 us a game); the rest of the snapshot is 0.02 s.

The plan figures exclude the gather (reading the sources' listings) and the destination listing, which depend on the source and the share; they are measured by the trial run of step 5.
Verification costs about six times the plain copy, which is why it is off by default.

BIOS (Release, same machine, `RETRO_PERF=1 RetroManagerTests -tc="listxml*"`): a generated made-up `-listxml` of 275 MB with 130,002 machines is read, streamed, in 2.14 s (128 MB/s); 100,000 closures (290,000 sets) take 0.131 s. The console BIOS plan reads one small text file per source and is not measurable next to the gather.

### Trial run on a real collection (step 5)

Release, same machine, `RealExportTests.cpp` (optional; see below). Scope: 2 console systems, 250 included games, no media paths in the project's games, the ROMs read from a disk image (one source) and a folder on a local disk (the other, which also holds the text files). The destination was an empty local folder.

| What | Result |
|---|---|
| first plan (gather of the wanted files from an image and a folder source included) | 0.09 s; add 254 files (245.2 MB: 250 ROMs, 4 text files), 2 game lists (253 KB of text); 243 files (241.7 MB) from the image, 11 files (3.4 MB) from the folder |
| Export Data, 4 workers, verify off | 7.1 s for 245.2 MB (34.6 MB/s overall, 254 files; the disk image is the slower source), 0 failures |
| second plan, nothing changed | 0.08 s, nothing to add, replace or remove; no game list to write |
| 6 games excluded (measured as the removed Export New Data; the same plan now also looks at the destination) | plan 0.08 s; 6 files (5.2 MB) removed, 6 game list entries removed, 2 game lists rewritten (each leaves its `.retromanager.bak`); nothing copied |
| Export Gamelists, nothing changed | nothing written |
| the 6 games included again, Export Data | 6 files (5.2 MB) copied in 0.1 s, 6 entries added |
| peak working set of the whole run (project load, import, 4 plans, 4 exports) | 95 MB |

Checks that held: every manifest file is there with its recorded size; no file is under the root that is neither in the manifest nor in `.retromanager`; each game list has one entry per exported game and every `<path>` resolves; the source ROM folders had the same file count and total size before and after (listing only); no name had a character or ending Windows cannot hold. The only problem the plan reported was one note: no BIOS list entry for the 2 systems (neither needs a BIOS). The console BIOS planning found the project's folder source marked for BIOS files; a project without arcade systems gives no MAME-list note (the text when arcade systems are present and `MameListXmlPath` is empty is "MameListXmlPath is not set in the Games Config, so arcade games are exported without their parent, BIOS and device sets").

**With media** (stage 9). The same test also exports the destination's media (`ExportMedia` is on): scraped slots with an output tag, files used in place (a Pixelcade marquee) and the pictures of mixes. It prints counts only: the snapshot on its own, timed once (published files by origin kind, composed pictures by canvas size, snapshot problems); per plan the media to copy by origin kind, `composedToCopy` and the estimated bytes; per export the seconds and the copied size; and after the whole export a check that every published file is at the destination and in the manifest, that every 25th composed picture decodes at the canvas size of its plan, and the real size of the composed pictures to compare with the estimate (the game list check also resolves every media tag it knows). Run it as below, into the trial export folder only; nothing from the project (game names, paths) is printed. Release is the interesting build: the snapshot with a mix of 5,000 games takes about 0.7 s there.

Repeat it: set `RETRO_REAL_PROJECT` (a project folder, loaded and imported in memory, never saved) and `RETRO_REAL_EXPORT_ROOT` (an existing folder that is empty or was written by an export) and run `RetroManagerTests -tc="A real project can be exported*"`. `RETRO_REAL_EXPORT_SYSTEMS` (comma separated system ids; default: the first two console or handheld systems with included games) and `RETRO_REAL_EXPORT_MAX_GB` (default 20; a larger first plan is printed and nothing is written) are optional. Only counts, sizes and times are printed. The sources are read only; the test lists the source ROM folders before and after.

### Plan dialog rows (trial feedback, 2026-12-27)

`ExportPlanReport::Build` for a plan of 50,000 additions and 50,000 removals (100,000 items; the additions become three summary rows, the removals 2000 rows plus 48,000 kept for the Output panel): 0.10 s in Release, 3.4 s in Debug (`ExportPlanReportTests`, `[perf]`). The table shows at most about 2000 rows, and the view is virtual.
