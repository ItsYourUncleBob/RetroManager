# RetroImageTool: a disk image from the command line

`RetroImageTool.exe` is a console program that reads a Batocera disk image **in place and read only**: it lists what is in it, hashes
files, prints a file, and extracts only the files that are named. It is for scripts and agents that gather ROMs from images that are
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

`App/Tests/ImageToolTests.cpp` (in process, on made-up images of the test ext4 writer with 1 KB and 4 KB blocks and both descriptor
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
