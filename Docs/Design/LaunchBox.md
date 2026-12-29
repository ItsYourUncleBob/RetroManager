# LaunchBox as an image source

Code: `App/Src/Scraper/LaunchBox` (RetroManagerCore, no UI). Tests: `LaunchBoxScraperIndexTests`, `LaunchBoxDownloaderTests`, optional
`LaunchBoxRealTests`. Stage 6 step 4 (`Docs/Tasks/2026-12-27-scraper-core-and-cache.md`); plan decisions D22 to D24 and D28. The scrape job (another
step) calls `LaunchBoxResolver`; the UI commands "Download LaunchBox Data" and "Build LaunchBox Index" run the two task classes.

## What is downloaded, and from where

One file, `Metadata.zip` (about 107 MB), from `https://gamesdb.launchbox-app.com/Metadata.zip`, with the program's plain User-Agent `RetroManager` and
nothing else sent. It is fetched **only when the user asks** (`LaunchBoxDownloader::Download`): there is no automatic refresh and no check for a
newer dump. `LaunchBoxFiles::StatusOf(folder)` says whether a usable set is on disk (`Metadata.xml` exists and is not empty) and its date (the
time of `Metadata.xml`, which is when it was unpacked).

The files, in `{ScrapeCacheRoot}/LaunchBox/` (the folder the stage 4 name index also reads):

| File | Size (2026 dump) | Used for |
|---|---|---|
| `Metadata.xml` | 507 MB | `Game`, `GameAlternateName` and `GameImage` records: names, alternate names, images |
| `Files.xml` | 14 MB | `File` records of the Arcade platform: ROM file name to game name |
| `Mame.xml` | 44 MB | unpacked as the old tool did; **nothing reads it** (the old tool ignored it too) |
| `LaunchBoxImages.rmidx` | 77 MB | the image index of this program (below) |

The old tool's files in the same folder (`lbindex.dat`, `LaunchBoxNameIndex.cache`, `Metadata.zip`) are never read, changed or deleted by this code;
the index file has a name of its own.

### Unpacking

`ZipReader` of the library (miniz) streams each entry in blocks of at most 64 KB into `<name>.part`; no file is ever whole in memory, and the
CRC-32 of each entry is checked when its last block has arrived. miniz handles zip64, so a dump over 4 GB would open as well (the real one does
not need it). The zip itself goes to a side file (`Metadata.download.zip`) that is removed afterwards.

**The old set stays whole until the new one is complete.** Only when all three entries are written and verified are the `.part` files renamed over the
old files. An HTTP status other than 2xx, a failed connection, a file that is not a zip, a cut or damaged zip (CRC), a zip without `Metadata.xml`, a full
disk (free space is checked first) and a cancel all leave the old files as they were and remove what was written. Cancel is polled between blocks.
Renaming three files is not one atomic step; a failure in the middle of it (a file locked by another program) reports an error and removes the
remaining `.part` files, and the folder may then hold a mixture of old and new files; the stamp of the index (below) differs, so the index is built again.

## The image index (`LaunchBoxImageIndex`)

What the scraper needs, as flat arrays that load from the file with a handful of reads and are searched by binary search (no hash tables on disk or
in memory, so loading is a copy and memory is the size of the file):

- **game table**: key `platform|normalised name` (below) to LaunchBox `DatabaseID`;
- **arcade table**: lower-case ROM file name to `DatabaseID`;
- **images**: for every `DatabaseID` that has any, its image records in the order of `Metadata.xml`: type and region (numbers into small text tables;
  33 types, 26 regions in the real dump), file name (a text pool), CRC-32 (and a flag whether the record had one). 12 bytes per record plus the name.

Built by `LaunchBoxImageIndexBuilder`, a sink of the stage 4 `LaunchBoxRecordReader`.

### One pass for both indexes

The stage 4 name index (`LaunchBoxNameIndex`: fuzzy filter matching) and this index read the same records, so `LaunchBoxIndexBuilder::Build` takes an
optional second sink and `LaunchBoxImageIndexBuilder::Build` runs both in **one** streaming pass over `Metadata.xml` and `Files.xml`
(`LaunchBoxImageIndexStore::Get` hands the name index to `LaunchBoxIndexStore::Offer`, so the list filter finds it already built). The name index
has no file on disk (stage 4 measured 4.4 s, which did not justify a format); the image index does, because the scraper starts with it on every
run. When the image index loads from its file, the name index is built later on demand as before (about 4 s).

### Keys and matching rules: the old scraper's, not the filter's

The scraper must find the same games as the old tool, so its rules are ported rule for rule (`LaunchBoxNameKey`), and a real dump was used to check
that the result is the same (below). They differ from the name index of the list filter (`TitleText::NormalizeName`), which folds accents, removes
apostrophes and turns every symbol into a space to match fuzzily; the scraper wants exact keys:

1. lower-case (Latin-1, Latin Extended-A and Additional, Greek, Cyrillic, Roman numeral forms, circled and full-width Latin letters; the capital I
   with a dot becomes `i` and a combining dot): Qt's `toLower`, as far as the dump uses it;
2. trim; remove trailing `(...)` groups, as many as there are (the old `\s*\([^)]*\)\s*$`), noting whether any was removed;
3. each of `: ! ? ; ,` becomes a space; collapse every run of white space to one space; trim. Nothing else changes (hyphens, apostrophes, `&`, accents stay).

A **key is claimed** by a record of one of four priorities, and kept by the first record among equals: 3 a game's own name; 2 an alternate name; 1 a game's
name whose `(...)` was removed; 0 an alternate name so reduced. (`Arcade|popeye` is the alternate name "Popeye" of one game, not whichever
"Popeye (...)" came first.) An alternate name needs its game's platform, so alternate names are applied after all games (`GameAlternateName`
records follow the games in the real file, as the old tool relied on).

Not as the filter's index: no key is dropped for being short, made of noise words or shared by many games, there are no ", The" or " / " alternates,
and a title yields exactly one id (the old scraper had one). 

**Arcade.** `Files.xml` rows of platform `Arcade` give ROM file name (lower-cased whole) to game name; the id is that of key `Arcade|` and the
normalised game name; a later row of the same ROM replaces an earlier one (as the old hash did). For a system with `IsArcade` the ROM base name (the
file name up to its first `.`, lower case) is tried first, then the name; the old tool did this for MAME and FBNeo only, the table says the same
for all arcade systems.

**Platforms.** The old tool had one LaunchBox platform name per system. `Systems.json` (`LaunchBoxNames`) has a list; they are tried in order and the
first that has the game decides.

### Candidates (`LaunchBoxResolver`)

`Resolve` is the old `Resolve`: for each LaunchBox type of the wanted `GameImageMediaType` in order (`LaunchBoxMediaTypes`: for example
`Box - Front`, then `Box - Front - Reconstructed`), for each region of the request's priority (else the project's; North America, Europe, Japan and
World are appended when missing), the **last** record of that type and region in the file; when no region matches, the last record of the type;
then the next type. Region texts (`LaunchBoxRegions`): World is no region or "World"; Any is no region; North America includes "United States" and
"Canada". `ResolveAll` is the old `ResolveAll` (every record of the wanted types, in file order, for dimension search and alternatives).
`Ranked` is new: best first, then what `Resolve` would have returned had the earlier ones not been there; for a download that fails. A candidate
holds URL, file name, CRC (decimal text, empty when none), raw region, `DatabaseID` and raw type. The resolver is immutable, so threads may share it.
31 of the 45 `GameImageMediaType` values have LaunchBox types; the other 14 (mixes, wheels, bezels, maps, SteamGrid and the like) resolve to nothing.

### Image URL (`LaunchBoxImageUrl`)

`https://images.launchbox-app.com/` and the file name, as the old tool built it: no folders, no platform, no credentials. File names are a GUID and `.png`
or `.jpg`; the old tool did not encode anything. Any byte outside letters, digits and `- . _ ~` is written as `%XX` here, which changes no real URL.
Images are fetched without a login and without a documented limit; the old tool allowed one LaunchBox transfer at a time (its `kMaxConcurrent`), which
the scrape job should keep.

## The index file

`{ScrapeCacheRoot}/LaunchBox/LaunchBoxImages.rmidx` beside the data, written through `<file>.part` and renamed. Little endian, structures as in memory.

```
char[4] "RMLB"; u32 version (2); u32 sectionCount;
Stamp: u64 Metadata.xml size, i64 its time, u64 Files.xml size, i64 its time
sections: u32 id; u32 reserved (0); u64 length; payload      (unknown ids are skipped; a payload may grow at its end)
  1 types:    u32 count, then u32 length + bytes each
  2 regions:  the same; entry 0 is the empty text
  3 games:    u64 poolSize, u64 entryCount, pool, entries {u32 offset, u32 length, i32 id} sorted by key
  4 arcade:   the same
  5 images:   u64 groupCount, u64 imageCount, u64 namePoolSize, i32 groupIds[], u32 groupStart[groupCount+1],
              Image[imageCount] {u32 nameOffset, u32 crc, u8 nameLength, u8 type, u8 region, u8 flags}, name pool
  6 text:     u64 recordCount, u64 poolSize, Record[recordCount] sorted by id, pool        (version 2; see below)
u32 "END!"
```

**When it is built again** instead of read: the file is missing, damaged (bad magic, a truncated or oversized section, an offset outside its pool, a
group table that does not add up; a damaged file is never trusted or crashes the reader), of another `version`, or its stamp differs from the files
now (size or time of `Metadata.xml` or `Files.xml`: a new download, or an edited file). A failure to save does not fail the index; it is reported as
`saveProblem` and the next run builds again. The build checks the stamp before and after, so data replaced during a build is an error, not a stale index.
`LaunchBoxImageIndexStore` also keeps the index for the session (key: folder, index file and stamp).

### Game text (section 6, version 2)

D28 makes LaunchBox a second source of text metadata (`Docs/Design/Metadata.md`). `WantsField("Game")` now also asks for `Overview`, `ReleaseDate`,
`ReleaseYear`, `Developer`, `Publisher`, `Genres`, `MaxPlayers`, `CommunityRating` and `CommunityRatingCount`, and the builder keeps one text record for
every `Game` record (name too), first record per `DatabaseID` winning, sorted by id. `FormatVersion` is 2, so a version 1 file is built again from
`Metadata.xml` (no download).

Record (64 bytes): `i32 id; {u32 offset, u32 length}` for name, overview, release date, developer, publisher and genres (into the text pool);
`float communityRating; u32 communityRatingCount; u16 maxPlayers; u16 reserved`. `LaunchBoxTextIndex::Find(id)` is a binary search.

**Image-only readers do not pay for text.** `Load` records where section 6 lies and skips it; `LaunchBoxImageIndex::Text()` reads it from the file the
first time it is asked and keeps it only weakly (it goes when nobody uses it). After building and saving, `LaunchBoxImageIndexStore` drops the in-memory
text (`ReleaseText`), so the index kept for the session is the image index alone. A damaged text section only loses the text (reported as a problem),
never the images. A file replaced since it was loaded (stamp) is refused rather than read.

## Measurements

Release build, the user's real dump (499 MB `Metadata.xml`, 14 MB `Files.xml`):

| What | Result |
|---|---|
| Build both indexes in one pass | 4.6 s; peak working set 245 MB (both indexes held, 217 MB after) |
| Image index | 243,650 name keys, 8,202 arcade ROM names, 1,297,165 images of 176,913 games, 33 types, 26 regions |
| Name index of the same pass | 183,052 games, 231,427 name keys, 9,763 arcade files (as stage 4) |
| Index file | 77.1 MB, written in 0.16 s |
| Load from the file | 0.08 s; the working set grows by 77 MB |
| Against the old tool's `lbindex.dat` (version 7, same data) | all 243,650 name keys with the same ids, all 8,202 ROM keys, all 176,913 image groups with the same records in the same order: no difference |
| Real download of the current dump | 106.9 MB in 5.6 s with unpacking (507 MB + 44 MB + 14 MB); the files parse (259,198 name keys, 1,381,504 images of 188,406 games) |

The comparison with the old file found, and the code now handles, characters the old Qt lower-casing changed: full-width Latin letters, Roman numeral
forms, the dotted capital I and a few Latin Extended letters (142 keys at first, none now).
