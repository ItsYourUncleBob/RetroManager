# The scrape cache

The scrape cache is the folder the old RetroScraper (a Qt program) built and that RetroManager now reads and writes, so that both programs can use
the same cache and nothing that is cached is downloaded again. This document is the source of truth for its on-disk format as RetroManager
implements it. It was checked against a real cache on 2026-12-27 (see "What was verified"). The code is `App/Src/Scraper/Cache`
(`RetroManagerCore`); `CacheDump` (`App/Src/CacheDump`) prints a cache and checks it.

## Layout

```
<cache root>/
  MediaCache.dat                        every downloaded (or only looked-at) media file
  ScreenScraperCache/<system>.dat       ScreenScraper's answers about the games of one system
  ScreenScraperCache/Raw/               raw answers kept by RetroManager (ignored by the old tool; later stages)
  LaunchBox/                            Metadata.zip, Metadata.xml, ... and the index (a later step)
  <system>/<FsSafe(game name)>/<Type>.<ext>
  <system>/<FsSafe(game name)>/<Type>_0001.<ext> ... _9999, then <Type>_overflow.<ext>
  <system>/_System/<SystemType>.<ext>
  .retromanager.lock                    present while a RetroManager process holds the cache
```

- `<system>` is the system id of RetroManager: the roms folder name, which is also the old platform enum name in lower case without its leading
  `k` (`kNes` is `nes`, `kGameCube` is `gamecube`). `<Type>` is the media type enum name (`BoxFront`), `<SystemType>` the system media type
  name (`SystemLogo`).
- `<ext>` is the source's `format` in lower case, else the suffix of the URL's path (after its last `.`), else `png`
  (`ScrapeCachePaths::FileExtension`).
- `FsSafe` (`ScrapeCachePaths::FsSafe`): each of `\ / : * ? " < > |` becomes `_`, trailing `.` and space are removed, an empty result is `_`.
- A free name is found by `ScrapeCachePaths::AllocateStorageLocation`: `<Type>.<ext>`, else the first free `<Type>_0001.<ext>` to `_9999`,
  else `<Type>_overflow.<ext>`.
- A record's storage location is a path relative to `<root>/<system>/` using `/` (`Game Name/BoxFront.png`), or an **absolute** path to a file
  the user referred to in place (media from a local file; it is never copied into the cache). Absolute means: it starts with `/` or `\`, or with a
  drive letter, `:` and a separator. `ScrapeCachePaths::ResolveStorageLocation` returns the file for either form. A record with source `Local`
  can also be an older real copy under the cache with a relative location.

## Encoding (Qt `QDataStream`, version Qt_6_0, big-endian)

Verified against a real cache, byte for byte, in both directions.

| Type | On disk |
|---|---|
| bool | 1 byte, 0 or 1 (any non-zero is read as true; only 0 and 1 occur) |
| i32, u32 | 4 bytes |
| i64, u64 | 8 bytes |
| QString | u32 **byte** length, then UTF-16 big-endian; `0xFFFFFFFF` is the **null** string; length 0 is the **empty** string. Null and empty are different on disk and are kept apart (`CacheString`). An odd byte length is corrupt. |
| QDateTime | i64 Julian day number, u32 milliseconds since midnight, u8 time specification (0 local, 1 UTC, 2 offset from UTC followed by an i32 offset in seconds). `QtDateTime` holds the raw values. A null `QDateTime` is day `INT64_MIN`, time `0xFFFFFFFF` (`IsValid()` is false). Specification 3 (a time zone object) is not supported and is an error. |
| list, hash | u32 count, then the elements |

- The real cache has no empty (length 0) strings at all; it has many null strings. Fields that were never set (`sourceUrl` of ScreenScraper
  records, `sha1`, `region` of local files, the game name of system records ...) are null. A record RetroManager creates must set the strings it
  means to be empty explicitly, and leave the others null, to match what the old tool writes.
- The real cache holds no non-BMP characters and no unpaired surrogates, but the conversion is lossless for them anyway: UTF-16 text becomes
  UTF-8 text in which a valid surrogate pair is one four-byte sequence and an unpaired surrogate keeps its own three-byte sequence (WTF-8), so
  converting back gives the same code units (`Utf16Text`; tested for all 65,536 code units). Such text is not valid UTF-8.
- The reader works on a buffer in memory, never reads past its end, and never allocates from a length it has not checked against the bytes that
  remain (a count is rejected unless `count * minimum element size` fits). A failure carries the byte offset.
- QDateTime values of the real cache are plausible: local time, in 2026, matching the dates of the files.

## MediaCache.dat

Header: u32 magic `0x524D4358` (`RMCX`), u32 version **4** (versions 1 to 3 are read; version 4 is written), u32 record count. Record:

```
i32 platform; QString gameName; i32 mediaType; i32 source;
QString sourceUrl, crc, md5, sha1, region, storageLocation;
u64 fileSize; i32 imageWidth; i32 imageHeight;
bool anyPreferred;                                  // written as "is preferred for any slot"; v4 reads the lists below instead
bool isSystemMedia; i32 systemMediaType;            // v >= 2
bool isPeekedOnly;                                  // v >= 3
u32 n, n x i32 preferredForTypes;                   // v >= 4
u32 m, m x i32 preferredForSystemTypes;             // v >= 4
```

- Upgrading in memory (as the old tool does): before version 2 the record is a game record; before version 3 it is not peeked-only; before
  version 4 a set `anyPreferred` flag becomes "preferred for its own type" (`mediaType`, or `systemMediaType` for a system record). The next save
  writes version 4.
- `platform` is the old `PlatformEnum` integer = the `CacheId` of the system in `App/Assets/Data/Systems.json` (`CachePlatforms` maps both ways).
  `mediaType`, `systemMediaType` and `source` are the integers of `GameImageMediaType`, `SystemImageMediaType` and `MediaSource` (append-only).
  Unknown integers (an unknown platform, a media type of a newer program) are kept as they are and written back untouched; the typed accessors of
  `MediaRecord` cast.
- A game record's key is (platform, exact game name); a system record has a null/empty game name. `isPeekedOnly` marks a candidate whose size was
  looked at but that was never downloaded (empty storage location, size 0, for good). `sourceUrl` is empty for ScreenScraper (its CRC is its identity)
  and `https://images.launchbox-app.com/...` for LaunchBox.
- **Order**: records are written in id order, which is file order (the old tool keeps them in a `QMap` keyed by the in-memory id, assigned in file
  order on load and increasing on add). `MediaCacheStore` does the same: a loaded file that is saved unchanged is identical to the byte; new records
  go last; removing a record leaves the order of the others.
- Lookups (same semantics as the old `MediaCacheStore`): by platform + game name, by platform + game name + type, system records by platform + type,
  by URL or CRC (`FindByUrlOrCrc`: the URL first, then the CRC; the record must belong to the **platform asked for**, because sibling platforms
  share URLs and CRCs; peeked-only records can be skipped), counts (peeked-only records do not count), `SetPreferredForSlot` (pins a record for a
  slot and clears the slot from the other records of the game), `UpdateStorageLocation`, `RemoveRecord`. `AddPeekedIfUnknown` is the old "peeked
  upsert": nothing is added when the URL or CRC is already known for the platform.

## ScreenScraperCache/<system>.dat

Header: u32 magic `0x52535343` (`RSSC`), u32 version **4**, u32 game count. Game:
`QString gameName, gameId, systemeId; QDateTime lastFetched; bool found; u32 mediaCount;` and per media
`QString type, parent, region, support, crc, md5, sha1, format; u64 fileSize`.

- A URL is never stored (ScreenScraper media URLs carry the account's credentials); they are built when they are used.
- `systemeId` is the game's own `systeme.id` from the answer, which can differ from the system that was asked about (arcade). It is null for a
  game that was not found (`found = false`, a confirmed miss that is cached too) and for a few entries.
- **Order**: the old tool writes in the iteration order of a `QHash`, which cannot be reproduced after changes. `ScreenScraperShard` keeps the order
  of the file; a replaced entry stays where it was and a new entry goes last. A loaded and unchanged shard is saved byte for byte.
- A shard with an older version (1 to 3) is **dropped** as the old tool drops it: the shard is empty (`WasDiscarded()`), it may be saved over, and
  the entries are fetched again. This cache can be wiped and rebuilt at any time. (The real cache has one such file.)
- `IsFresh(name, refreshDays, now)` is the old test: calendar days from `lastFetched` to `now` (`QDateTime::daysTo`) are less than `refreshDays`.

## Safety (plan 7.3)

- A **missing file** is an empty store.
- A file with an **unknown magic**, a **newer version**, a version 0, **trailing bytes**, or data that **does not parse** is an **Error** from
  `Load`. The store stays empty and keeps the error; `Save` then returns an Error and does not touch the file. The old tool treats such a file as
  empty and overwrites it on the next save; RetroManager never does (the user decides: move the file away or restore it).
- A **save is atomic** (`CacheFileIo::WriteAtomic`): the bytes go to `<name>.tmp-<random>` in the same folder, are flushed to the disk and the file is
  renamed over the old one. When anything fails the temporary file is removed and the old file is intact.
- **Lock** (`ScrapeCacheLock`): `<root>/.retromanager.lock`, opened with no write sharing and delete-on-close for the life of the object. A second
  RetroManager process gets the error "the scrape cache is in use by another RetroManager process (process id N)" instead of a lock. The operating
  system closes the handle and removes the file when a process ends, also after a crash; a file left behind by anything else is held by nobody
  and is taken again. **The old tool does not know this lock** and can still write the same cache at the same time: do not run both on one cache.
  Code that changes a cache takes the lock first (the stores themselves do not, so that tools like `CacheDump` can read a cache that another
  process holds).
- The stores are not thread safe; the scrape job owns them on one thread.

## CacheDump

`Build\<Preset>\Bin\CacheDump.exe <cacheRoot> [command]`; it only reads.

| Command | Prints |
|---|---|
| `summary` (default) | per file: magic, version, size, record counts; for `MediaCache.dat` the counts per platform, game media type, system media type and source, and the peeked-only, system, absolute-location and preferred counts; for each shard the games, found / not found, media entries |
| `media [--system id] [--game text] [--limit n]` | one tab-separated UTF-8 line per record: system, game, `game`/`system`, type, source, region, width, height, file size, flags (`P` peeked-only, `F` preferred), crc, source URL, storage location |
| `screenscraper <system> [--game text] [--limit n]` | one line per game: system, game, game id, systeme id, last fetched, found, media count |
| `verify` | per file `identical`, or the first differing byte offset; a shard of an old version is reported as skipped |

`--game` is a case-insensitive (ASCII) substring of the game name. The platform integers are shown as system ids using the `Systems.json` of the
build (`--systems <file>` names another table; without a table they show as `#21`). Exit codes: 0 done (verify: every file identical or
skipped), 1 a file differs or cannot be read, 2 usage.

## What was verified (2026-12-27)

On a master copy of a real cache (read only): `MediaCache.dat` version 4 with 40,501 records (13,035,831 bytes) and 37 `ScreenScraperCache`
files (36 of version 4 with 3,713 games, one of version 3). Every file was read completely; every record of the 37 version 4 files, written
again from memory, is **identical to the byte**; the stores were also run through their real load and save path on a copy and the saved files have
the same SHA-256 as the originals. The release build parses `MediaCache.dat` in about 0.09 s and writes it in about 0.06 s (the whole `verify` run
takes about 0.7 s, peak working set about 70 MB). The test `A real scrape cache reads and writes back byte for byte` repeats this when
`RETRO_REAL_SCRAPE_CACHE` names a cache root (optionally `RETRO_REAL_SCRAPE_ROUNDTRIP` names a scratch folder for the save-path run).

Not verified, and no longer required: that the old RetroScraper opens a cache that RetroManager has *changed*. The user does not expect
to use RetroScraper again (2026-12-28). The format stays the old one, and the read, rewrite and compare check above stays. Also not
verified: `QDateTime` specification 3 (time zone), which does not occur in the real cache.

## Videos and manuals

The game media types 45 (`Video`), 46 (`VideoNormalized`) and 47 (`Manual`) are stored like any other: the integer in `mediaType`, the real size in `fileSize`, width and height 0, the file `<game>/Video.mp4`, `<game>/VideoNormalized.mp4` or `<game>/Manual.pdf`. Nothing decodes them (the verifier and CacheDump only look for the file). The cache format version is unchanged. See `VideosAndManuals.md`.

