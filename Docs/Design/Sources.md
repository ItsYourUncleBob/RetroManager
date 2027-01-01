# Sources, game lists, scan, hashing and the ROM index

This document describes what reads a collection: the readers of disk images and folders (`App/Src/Sources`), the game list
reader (`App/Src/GameLists`), the folder scan (`App/Src/Import`) and ROM hashing with its index (`App/Src/Hashing`). All of it
is in `RetroManagerCore`: no UI, no writing into a source. The import services that use it come next (stage 3, step 4).

## Reading sources

`FileSource` is one interface over a disk image (`DiskImage`) and a folder (`ShareFolder`). Files are addressed by share path
(`/roms/snes/Game.sfc`, see `SharePath`). The source is opened once and is read only.

- Every method is const and may be called from any number of threads. `OpenFile` gives a `GenericData::IReadSource`, the
  library's random-access interface, so `ZipReader` and `BlockHasher` work directly on a file inside an image. The sources'
  `Read` is not const (the library's contract) but is safe from several threads at once. Reads of one image file go through one
  file handle with a mutex: threads share correctness, not speed; a worker that wants speed opens the image again.
- Streaming uses the library's `IByteSink` and a `const std::atomic<bool>*` cancel flag.
- A disk image has a GPT (CRC checked, falls back to the backup), and an ext4 SHARE partition: extents, 32 and 64 bit group
  descriptors, 1 KB and 4 KB blocks, symbolic links followed inside the file system (depth 8, 40 per lookup, loops reported;
  `/userdata` is removed from absolute links). A missing path is not an Error; damage is an Error that says what was being read.
  Not supported (each is an Error): ext2/ext3 block maps, compression, meta_bg, encrypted file systems, inline directories,
  4 KB-sector disks. The FAT32 BOOT partition is not read.
- A folder has the layout `<root>/roms/<system>` or `<root>/<system>`; `SystemDirectory(systemId)` answers for both.
- `MemFileTree` is a snapshot of a source below a directory, for callers that ask about thousands of paths.

## Game lists

`GameListReader` reads a `gamelist.xml` with the library's `XmlDocument`: from a `FileSource` (image or folder), from a local
file, or from text. The result is a `GameListResult`: a `GameList` (platform, games, folders) and a list of problems.

- Every field the old reader read is in `GameListEntry`, with its defaults. Text is kept as found (names may have spaces at the
  ends). Dates are kept as found; `GameListValues::NormalizeDate` turns the formats seen in old data (`yyyyMMddThhmmss`,
  `dd/MM/yyyy`, `yyyy-MM-dd`, `yyyy`, ...) into `yyyyMMddThhmmss`, and gives an empty text for what it cannot read (`199?`).
- `mediaPaths` holds every tag that is not a scalar field, by lower-case tag name, value as found; the fifteen standard media
  tags are also named fields. Tags are matched without regard to case; the first element of a kind decides, as before.
- Tolerated: a UTF-8 byte order mark, missing and empty tags, `<folder>` entries (their own list), the `id` and `source`
  attributes of `<game>`, `true`/`false`/`1`/`0`/`yes`/`no`, entities and CDATA, a missing `<provider>`. `<hash>` stands in for a
  missing `<crc32>`. A missing name comes from the file name of the path (without the last extension).
- A file that is not well-formed, or whose root is not `<gameList>`, is an Error with the file and the line. A problem inside one
  entry (a number that is not one, an entry without a path) is in the problem list; the entry is kept.

## Folder scan

`RomScanner::Scan` lists the candidate ROMs of a system in a source. The import scans every ROM source, with or without a game list,
and adds the ROMs the list does not cover (`Import.md`, "ROMs the list does not mention"); `scanWhenGameListExists = false` stops the
scan at a list and remains for callers that want only that.

- Where: `SystemFolderMap::DirectoryFor` (today the folder is named by the system id; the one place to change when other folder
  names must map to systems).
- A file is a candidate when its last extension, lower-cased, is one of the system's extensions. The scan goes down at most four
  levels of sub-folders. A folder `<name>.daphne` is a candidate too (a Daphne game is a folder), when the system lists
  `.daphne`; it is not searched.
- Skipped: names that start with a dot (this includes `.retromanager`), folders named `media`, `images`, `videos`, `manuals`,
  `snap`, `wheel`, `marquee` and `downloaded_*` (the old import's list, any case), `gamelist.xml`, symbolic links to folders, broken
  links.
- Playlists: every `.m3u`, `.cue` and `.gdi` is read, whether or not the system lists its type (paths are relative to the
  playlist, any case). A playlist is a candidate when its type is listed, or when it names a candidate (else its game would
  be lost with its members; `.cue` and `.gdi` are decided before `.m3u`, which may name them). The candidates a candidate
  playlist names are moved out of `roms` into `parts`. `playlistLinks` records every file any playlist names, of any type:
  the file of exactly that spelling, else those that differ only in case, else the name as written.
- Result: relative path, share path, size, modification time and default name (file name without extension), sorted by path
  without regard to case; the parts and playlist links; whether a `gamelist.xml` is there (the import then reads the list); warnings for what could not be read.

## Hashing

`RomHasher::Hash` computes size, CRC-32, MD5 and SHA-1 through an `IReadSource`. A file named `*.zip` that is a readable zip with
exactly one file entry (folder entries do not count) is hashed by that entry's uncompressed bytes, streamed through
`ZipReader::ReadEntryTo` into a hashing sink, so nothing large is held in memory. Anything else is hashed as the file: `.7z`,
`.chd`, a zip with no entry or several. A zip that cannot be read, or whose entry fails its CRC, is hashed as the file and the result
says why (`problem`). The result records which was hashed (`File` or `ZipEntry`, and the entry name). Arcade systems are not hashed
(`ShouldHash`).

`RomHashBatch` hashes the ROMs of one source on a `GDWorkerPool`, one task per file, and delivers on the main thread through the
`GDMainThreadQueue` the pool was made with (a headless tool or test drains it by hand). It reports each file (`FileDone`), progress
(files and bytes), can be cancelled, and may be destroyed at any time (tasks hold the source through a `shared_ptr`). Hashes are put
into the ROM index; the batch asks the index first and reads only the misses; the index is saved when the batch ends.

## ROM index

`RomIndex` remembers the hashes of a source's files so that a file is hashed again only when its size or modification time changed.
A JSON file:

```
{"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[
  {"path":"snes/Example Quest.zip","size":123,"time":1700000000,"hashedSize":456,
   "crc32":"..","md5":"..","sha1":"..","hashed":"zipEntry","entry":"Example Quest.sfc"}, ...]}
```

`path` is the key the caller chooses (the batch uses `<system id>/<relative path>`), `time` is seconds since 1970, `hashed` is `file` or
`zipEntry`. Entries are sorted by path. A lookup hits only with the same size and time. A save writes `<name>.tmp` and renames it, so a
failed save leaves the old file. A damaged file is ignored with a warning and replaced at the next save.

`RomIndexLocation` decides where it lives: `<source root>/.retromanager/RomIndex.json` for a folder source that can be written (a probe
creates and removes a small file, and leaves nothing behind), else `<project folder>/.retromanager/RomIndex/<source id>.json` (a disk
image, a folder that cannot be written, or when "may write into the source" is off; the parameter is the hook for an application
setting). The source id is made safe as a file name.

## Measurements

Release, AMD Ryzen Threadripper 3970X (32 cores), `RetroManagerSourcesPerf` with generated data, each phase in its own process;
files had just been written, so reads came from the operating system's cache:

| What | Result |
|---|---|
| Read a generated game list of 20,000 games (13.1 MB) | 0.35 s (56,000 games/s); peak working set 162 MB (27 MB before reading) |
| Hash 384 MB (8 files of 48 MB), one thread | 2.94 s, 131 MB/s |
| Hash 384 MB, 31 threads | 0.39 s, 989 MB/s |
| Scan 5,000 small files | 0.015 s |
| Batch over 5,000 small files (a fifth are zips), no index, 31 threads | 1.16 s |
| The same with the saved index (1.0 MB file, loaded in 0.03 s) | 0.003 s, nothing opened |

## Import

The import commands built on these readers (snapshot, read, plan, apply in one transaction), their rules and the hash service are in `Import.md`.
