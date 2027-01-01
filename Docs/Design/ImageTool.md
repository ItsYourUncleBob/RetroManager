# RetroImageTool: a disk image from the command line

`RetroImageTool.exe` is a console program that reads a Batocera disk image **in place and read only**: it lists what is in it, hashes
files, prints a file, extracts only the files that are named, and adds the games of an image to a collection (merge). It is for scripts and agents that gather ROMs from images that are
hundreds of gigabytes in size and mostly media: nothing is mounted, nothing is copied as a whole, no administrator rights are needed.
The code is `App/Src/ImageTool` (in `RetroManagerCore`, so the tests call it without starting a process; `Main.cpp` only brings the
arguments and the console) and is built on the readers of `Sources.md` (`DiskImage`, `Ext4FileSystem`) and the ROM hashing of
`Import.md` (`RomHasher`). The image browser (`ImageBrowser.md`) is the interactive counterpart.

```
RetroImageTool <command> <image> [arguments] [options]
```

| Command | Does |
|---|---|
| `partitions <image>` | the GPT partitions, which one is the SHARE partition and whether its file system is readable |
| `list <image> [<folder>]` | the entries of a folder (default `/`); `--recursive`, `--include`, `--exclude` |
| `hash <image> (<path>... \| --from-list <file> \| -)` | CRC-32, MD5 and SHA-1 of files, read inside the image |
| `cat <image> <path>` | the bytes of one file on standard output |
| `extract <image> --to <folder> (<path>... \| --from-list <file> \| -)` | copies named files; `--flat`, `--strip <n>` |
| `extract-tree <image> <folder> --to <target>` | copies a folder with everything below it; `--include`, `--exclude` |
| `merge-plan <image> <collection> --out <plan.csv>` | writes a plan of what the image has that the collection has not; `--lists <folder>`, `--system <id>` |
| `merge-apply <plan.csv> <image> <collection>` | copies the `add` rows of a plan into the collection; `--dry-run` |
| `help`, `--version` | usage text with one example per command; the version as a JSON line |

`--quiet` (`-q`) switches progress off. `Build\Win64-Release-Static\Bin\RetroImageTool.exe help` prints the full text.

Paths inside the image are share paths (`/roms/snes/Game.sfc`); the leading slash is optional and backslashes are accepted. A list file
has one path per line in UTF-8; blank lines and lines starting with `#` are ignored; a byte order mark and CR LF are accepted; `-` (or
`--from-list -`) reads the list from standard input.

## Output

Standard output holds **one JSON object per line** (compact, UTF-8, keys in a fixed order) and nothing else (`cat` writes the file's
bytes and nothing else; `help` writes text). Progress and warnings go to standard error. Every command ends with a summary line, and
every failure is a JSON line too, so a program that drives the tool never parses standard error:

```
{"path":"/roms/snes/Example Quest.sfc","type":"file","size":4194304,"modified":1700000000}
{"path":"/roms/snes/Latest","type":"link","size":4194304,"target":"Example Quest.sfc","resolves":"file"}
{"path":"/roms/snes/Missing.sfc","error":"does not exist in the image"}
{"summary":{"command":"list","path":"/roms/snes","files":2,"dirs":0,"links":1,"bytes":4194304,"failures":1,"cancelled":false,"elapsedSeconds":0.012}}
```

- `list`: `type` is `file`, `dir` or `link`; a link carries the size and kind of what it leads to, its text (`target`) and `resolves`
  (`file`, `dir`, `broken`, `loop`, `too-deep`); links are never walked into. `modified` (seconds since 1970) is there when the image
  has it. `bytes` in the summary is the total of the files.
- `partitions`: `index`, `name`, `typeGuid`, `partitionGuid`, `startLba`, `start` and `size` in bytes, `role` (`share`, `boot`,
  `other`) and for the share `fileSystem` (`ext4`) or `fileSystemProblem`.
- `hash`: `{"path","size","crc32","md5","sha1","hashed":"file|zip-entry","entry","entrySize"}`. A `.zip` with exactly one file entry
  is hashed by that entry's bytes (the rule of the application's ROM hashing, `Sources.md`), reading the zip inside the image;
  `--raw` hashes the file itself. `problem` says why a zip was hashed as a file.
- `extract`, `extract-tree`: `{"path","destination","size","crc32","md5","sha1","status","seconds"}` with `status` `copied`, `present`,
  `conflict` or `error` (plus `error`, `link`, `renamed`); `extract-tree` also writes `{"path","status":"skipped","reason"}`. The
  hashes are those of the file's bytes as stored in the image, even for a zip (compare with `hash --raw`).

Invalid UTF-8 in a name (ext4 allows any bytes) is shown as U+FFFD. Usage errors and an unreadable image are lines `{"error":...}` /
`{"path":<image>,"error":...}` on standard output as well as a sentence on standard error.

**Exit codes:** 0 everything done; 1 some items failed (missing file, read error, conflict) or the run was cancelled; 2 usage error;
3 the image cannot be read (not found, no GPT, no readable SHARE partition).

## Patterns

`--include` and `--exclude` (repeatable) are globs matched without regard to case (ASCII) against the path below the folder that is
listed (`snes/Game.sfc` when listing `/roms`). `*` is any text within one name, `?` one character, `**` any number of folders, none
included: `**/*.zip` is every zip at any depth (also at the top), `**/media` every folder named media, `media/**` the folder and
everything in it. Exclude wins. Without include patterns everything is wanted. Folders are walked into unless excluded, so exclude a
folder itself (`**/media`) to skip it cheaply; an excluded folder is not even read.

## Extraction

- **Layout.** `extract` keeps the folders below `--to` (`/roms/snes/Game.sfc` gives `<to>\roms\snes\Game.sfc`); `--flat` puts every file
  directly in `--to`; `--strip 1` removes the first folder (`<to>\snes\Game.sfc`). `extract-tree` keeps the structure from the named
  folder's own name down (`/roms/daphne/game.daphne` gives `<to>\game.daphne\...`).
- **Safe writing.** Each file is written to `<name>.part-<random>` beside its destination, hashed while it is read from the image,
  **read back from the disk and compared** (size, CRC-32, MD5, SHA-1), and only then renamed. A failure, a failed check or Ctrl+C
  (`CTRL_C_EVENT`, Ctrl+Break, closing the console) deletes the partial file; the run stops after the current block of 4 MB, writes the
  summary (`"cancelled":true`) and exits 1.
- **Resume.** A destination that exists with the same size and the same hashes is left alone (`present`): running the same command again
  after an interruption copies only what is missing. One with other content, or a folder in the way, is never touched: `conflict`, an
  `error` text, counted as a failure. When two files map to one name (`--flat`, or names that differ only in what was replaced) the
  second is such a conflict. The image is read once for a `present` check and once for a copy.
- **Names.** A name that is not plain on Windows (`ExportNames::IsSafe`, plus the device names CON, PRN, AUX, NUL, COM1 to 9, LPT1 to 9) is
  changed (`_` for each bad character and for a trailing dot or space, `_` in front of a device name); the line says `"renamed":true`
  and gives the destination actually used.
- **Links.** A link to a file is extracted as that file under the link's name (the line has `link`); `extract-tree` reports a link to a
  folder, a broken link and a loop as `skipped`; `extract` of such a path is an `error`.
- **Never written:** the image, its folder's other files, anything outside `--to`. The tool refuses a destination that is the image
  file itself; it does not forbid a `--to` beside the image.
- **Long paths.** Destinations over 240 characters are opened with the `\\?\` prefix (`\\?\UNC\` for network paths), so the limit of 260
  does not apply, whatever the system's long-path setting.

## Merging into a collection

A **collection** is a folder with `roms/<system>/`. `merge-plan` compares the image with it and writes a plan; the user reads and edits
the plan; `merge-apply` copies what the plan says `add` for. `merge-plan` writes nothing into the collection, `merge-apply` never
overwrites or deletes anything in it, except that a game list is replaced after a backup of it was made. The code is
`App/Src/ImageTool/Merge*`.

### The plan

CSV, UTF-8 with a byte order mark and CR LF (`CsvUtil` of the library), one row per game, columns `action, system, source, target,
name, size, hash, reason, matched`:

- `source` and `target` are share paths, `/roms/<system>/...`, of the start file (or folder) in the image and in the collection.
- `name` is the `<name>` the game list gets: the official title without its tags when matched, else the name in the image's list, else
  the file name without its extension.
- `size` is the total of the bytes of **every file of the game**.
- `hash` is `md5:<HEX>` of the content of the start file (a one-file zip: of the file in it); empty for a folder and for a large file
  that was not read.
- `matched` is the collection file or earlier row the game was found to be a duplicate of, else the official title.

`--out` is never written over and may not lie inside the collection's `roms`. A cancelled run writes no plan. `merge-apply` accepts
the file as a spreadsheet saved it: columns in any order, commas, semicolons or tabs; it must be UTF-8.

| Action | Meaning |
|---|---|
| `add` | will be copied |
| `present` | the collection has this content |
| `possible duplicate` | the collection, or an earlier row, has a game of this title (or this content, or a file of this name) |
| `not a game` | by the import's checks |
| `review` | the user has to decide; change it to `add` to copy the game |

### Which systems

Per folder of the image's `/roms` (`--system` limits them). Left out as a whole, each with one JSON line and no rows: folders that are
not system ids, links to folders, arcade systems (`IsArcade`) and `daphne`, and systems the collection has no folder for (the line has
the number of games).

The system table is **built into the library** (`Systems/EmbeddedSystemTable`): CMake writes the bytes of
`App/Assets/Data/Systems.json` into a generated file when it configures, and configures again when the table changes. So the static exe
needs no file beside it, the JSON file stays the only source of the data, and the application reads the file as before.

### Games

The files of a system are what the import reads of a source that is not marked complete: the image's `gamelist.xml` plus a scan of
the folder (`RomScanner`, `ImportScanMerge`). Listed entries whose file is missing are only counted (`listedButMissing`). One row is a
game with everything it needs (`MergeUnitBuilder`):

- an `.m3u`, `.cue` or `.gdi` with the files it names, nested too; a named file that is not there, or outside the system's folder, is
  `review`;
- for a ScummVM start file (`.scummvm`, `.svm`) the folder with its stem beside it, else the sub-folder it lies in; at the top with no
  such folder: `review`;
- a folder the list names as a game, with everything below it.

Links to files are followed; a link to a folder or a broken link counts as a missing file. A file that a playlist names gets no row
of its own unless the list names it and not the playlist (the import's rule).

### Deciding, in this order

1. **Not a game:** `GameFileClassifier`.
2. **Present:** the content of a one-file game is in the collection's game list (`<md5>`, else `<crc32>`, of an entry whose file is
   there), or every file of the game is at its place in the collection with the same content.
3. **Possible duplicate:** the collection has this ScummVM game or another version of this game (both below), a game of this title
   (names and file names of its list entries, and file names of game files no list names), or a file at the target. A start file over
   64 MB with such a title or file is not read.
4. **Review:** a missing part, an empty folder, no ScummVM folder, or a game of several files with a name that is not usable on this
   computer (renaming one would break what names it). A single file with such a name gets a safe `target`.
5. **Consoles and handhelds** (every system whose `Category` is not `Computer` or `Engine`), with `--lists <folder>` (a clone is
   `review` before these rules):
   `<folder>/<system>/*.dat` are the official lists (`DatFileReader`).

   | | Action |
   |---|---|
   | content on the list (one file) | `add` |
   | name on the list, and the content cannot be compared: several files, a title with several files, a packed file (`.7z`, `.chd`, `.rvz`, `.cso`, ...) | `add`, "name only" |
   | name on the list, other content | `review` |
   | not on the list, or no list | `review` |

   "Name" is the whole file name without its extension, tags included; a multi-disc `.m3u` also matches when every disc it names does.
6. **Home computers and ScummVM** (`Computer`, `Engine`): `add` when the image's game list names the file, else `review`.

A game that would be `add` but has the ScummVM id, the content, the version of one game or the title of an earlier `add` row is
`possible duplicate`; one with the same target is `review`.

### When content says which game it is

A checksum is compared (with the collection's lists, with earlier rows and with the official lists) only when the game is one file,
the file is not empty and it is not a file that names others (`.m3u`, `.cue`, `.gdi`, `.scummvm`, `.svm`, `.daphne`): different games
have equal ones. The same holds for the checksums of the collection's list. Such a game can still be `present`: every file of it is in
the collection at its own place with the same content.

### Versions of one game

In a parent/clone DAT an entry with `cloneof="<parent>"` (clrmamepro form: `cloneof <parent>`) is another version of its parent; an
entry without it is the chosen title. The **game** of an entry is its parent, or itself. A DAT without `cloneof` makes every entry a
game of its own. The discs of a game are entries with parents of their own, so they stay apart. This is for consoles and handhelds
with a list:

- **The collection's games.** For each listed or unlisted game file of the collection: the entry with the content its game list
  gives (no file is read for this), else the entry with its file name, without translation tags (`(Translated En)`, `[T-En ...]`,
  `[T+Eng ...]`).
- **The row's entry** is found by content, else by name; for the game only, a translated copy in the image also counts as the entry
  without its translation tags.
- After `present`, a row whose game the collection has is `possible duplicate`, "the collection has another version of this game",
  with that file in `matched`. The title search also tries the entry's name and its parent's.
- Else a row whose entry is a clone is `review`, "another version is preferred", with the parent in `matched`. So only a chosen
  title can be `add`, whether or not the image has the parent.
- Of two rows of one game only the first is `add`.

### ScummVM games

Titles differ too much to tell these apart, so the start file (`.scummvm`, `.svm`) is read (`MergeScummVmId`; up to 1 KB, first line):
`engine:id` or `id`. A file that is empty or holds other text, such as the title, is named by the id, when its name has only letters,
digits, `-` and `_`. Ids are compared in lower case; equal ids of two different engines are different games.

- The collection's ids come from all its start files, listed or not. A row with one of them is `possible duplicate`, "the collection
  has this ScummVM game", with the collection's file in `matched`.
- Of two rows with one id (two languages, say) the second is `possible duplicate`, "an earlier row has this ScummVM game".
- Where the ids differ or one side has none, the title search applies, with the start file's folder name as a further title on both
  sides.

**Same title** (`MergeTitleIndex`): `GameTitleMatcher` at 0.97 or more, that is the same words whatever their order, articles, region
and version tags. Titles with and without a subtitle are two games. Tags that name a disc, disk, side, tape or part keep games apart.

Standard output has a line per left out folder, warnings, a line per system (number per action, `addBytes`) and the summary.

### Applying

Each `add` row is checked again, all rows before anything is written: the system exists in the collection; the target is
`/roms/<system>/...` with names that are plain on this computer (`MergeTargets`: no `..`, drive, backslash or device name) and does not
lead out of the system's folder through a link; the game is read again from the image and has the plan's total size; the start file
has the plan's hash. A row that fails is an error and the others go on. The other files of a game go beside the target as they lie
beside the source; a changed target name renames only the start file (or the folder).

A target that is there with the same content is `present`; with other content it is a `conflict`, and then **nothing** of that game is
copied. The free space of the collection is checked for all files to copy before the first one.

Files are copied by `FileExtractor` (partial file, read back and compared, renamed), the start file last. After the files of a system,
its `gamelist.xml` gets the games whose files are all there before `</gameList>` (`GameListEntryAppender`: `<path>`, `<name>`,
`<crc32>`, `<md5>` upper-case in the list's own line ends and indentation, every other byte unchanged). Files that only name other
files (`.m3u`, `.cue`, `.gdi`, `.scummvm`, `.daphne`) and folders get no checksums, as with "Write Missing Checksums to Source". A
game with a missing part gets no entry, and a line with `"status":"not listed"` says so. Paths already listed are not added. The old
list is backed up and replaced by `GameListReplacer`, which "Write Missing Checksums" uses too; a list that is a link, is empty, is
not clean UTF-8 or does not parse is left alone and reported; where there is none, one is made.

What was done is written as JSON lines to standard output and, except with `--dry-run`, to `<plan file>.applied-<YYYYMMDD-HHMMSS>.jsonl`
beside the plan: per file `image`, `source`, `target`, `size`, `status` (`copied`, `present`, `conflict`, `skipped`, `error`;
`would copy` in a dry run) and the hashes of the file's bytes; per game list `list`, `entries`, `status`, `backup`. Ctrl+C stops as in
`extract`; the games that did arrive are listed, and running the same command again goes on.

Media is not copied, and nothing of the collection's manifests is touched.

## Reading

The image is opened with `std::ifstream` (Windows shared mode: other programs may read or write the file meanwhile, and a network path
(UNC or a mapped drive) works); the GPT and the ext4 structures are read on demand and nothing is cached beyond the group
descriptors. File content is read in blocks of 4 MB (`cat`, `extract`) or 256 KB (`hash`, the hashing library's block). Limits are those
of the readers (`Sources.md`): GPT disks with 512-byte sectors, an ext4 SHARE partition (extents, no inline directories, no
encryption), the FAT32 BOOT partition is not read.

## Static build

The program needs no Visual C++ runtime on the computer it runs on. The library is compiled as part of this build, so the runtime is
chosen for the whole tree: the preset **`Win64-Release-Static`** sets `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` (the static `/MT`
runtime) and `RETRO_IMAGE_TOOL_ONLY=ON`, which builds only `RetroManagerCore`, `RetroImageTool` and what they link, without SDL and
the UI (nothing in the tool uses them). The other presets, targets and their runtime are unchanged; in them `RetroImageTool` is built
too (with the dynamic runtime) so that the tests can start it.

```
Tools\Build.ps1 -Preset Win64-Release-Static
Build\Win64-Release-Static\Bin\RetroImageTool.exe help
```

`dumpbin /dependents` of the result lists only `KERNEL32.dll`. The preset has no tests of its own; the tests of the other presets cover
the same code, and `RETRO_IMAGE_TOOL_STATIC_EXE` (the path of the static exe) makes one test copy it alone into an empty folder and run
it there. Copy `RetroImageTool.exe` anywhere; it is a single file of about 0.8 MB.

## Tests

`App/Tests/ImageToolMergeTests.cpp` covers the merge (every action and reason, an edited plan, apply, game list bytes, dry run,
cancel and run again). `App/Tests/ImageToolTests.cpp` (in process, on made-up images of the test ext4 writer with 1 KB and 4 KB blocks and both descriptor
sizes: listing recursive and filtered, a sparse file, a file in many extents, links of every kind, hashes equal to hashing the same
bytes, the one-file-zip rule, `cat`, extraction byte for byte, list file and standard input, resume, conflicts, cancelling in the
middle of a file, a damaged image and a damaged file, names that need care, JSON escaping, long paths, usage errors) and
`ImageToolProcessTests.cpp` (the built program as a process: exit codes, the two streams, binary standard output, UTF-16 arguments,
standard input). The test writer gained one option, `TestExt4FileLayout::holeBetweenExtents`, for sparse files.

## Measurements

Release, static exe, a real image of 255 GB (SHARE partition 245 GB) on a mapped drive, read only; nothing was written but one small
file in a scratch folder.

| What | Result |
|---|---|
| `partitions` | 0.18 s including the process start |
| `list /roms` (225 entries) | 0.04 s |
| `list /roms/<system> --recursive`, 1,318 files (145 MB) | 0.15 s |
| the same for 3,986 files (3.8 GB) | 0.18 s; 0.06 s with the media folders excluded |
| `hash` of 20 files from 20 KB to 800 KB, 19 of them one-file zips | 0.42 s first time, 0.11 s again (cached) |
| `hash --raw` of one file of 329 MB | 5.5 s (57 MB/s) first time, 2.4 s (131 MB/s) again: hashing three algorithms on one thread is the limit |
| `extract` of one 0.8 MB file, then the same command again | copied in 0.04 s (hashes equal to `hash --raw`, and to the file on disk); then `present` |
| `merge-plan` of 3,979 SNES files (every version of every game), collection on a network share | 120 s |
| `merge-plan` of 6,936 C64 files | 98 s |
| `merge-plan` of 2,957 GBA files (larger files) | 428 s: every candidate is hashed |

In that trial nothing was proposed for `add` in SNES, NES, PlayStation or C64. The three GBA rows were other regions' versions that the
parent/clone list does not connect with the collection's version. A plan is therefore read before it is applied.
