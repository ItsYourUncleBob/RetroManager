# Identification (DAT files)

Code: `App/Src/Identify` (UI-free, in `RetroManagerCore`); the command is in `App/Src/Views` (`RetroServiceCommands`,
`Jobs/IdentifyGamesJob`). Tests: `DatFileReaderTests`, `IdentifyServiceTests`, `RetroServiceCommandsTests` (UI); measurement:
`RetroManagerSourcesPerf --phase identify | dat-dom | dat-stream`. Decisions D22 to D24 of the plan.

Identify Games names the games of a collection from the DAT files the user has (No-Intro, Redump, MAME, FBNeo, the libretro
database), found by the hashes that Compute Hashes stored. Nothing is bundled with the program and nothing goes online.

## Settings (Games Config)

- `DatPaths` (list of text): DAT files (any extension) or folders, searched below too for `.dat` and `.xml` files.
- `LibretroDatabasePath`: the folder of a libretro-database checkout or download. Its `.dat` files (`metadat/`, `dat/`) are
  searched below; the folders `rdb`, `cht`, `cursors`, `scripts` and every folder that starts with a dot are left out.

A relative path is relative to the project folder. The user's files win over the libretro database.

## Formats read (`DatFileReader`)

The form is found from the content: a first character `<` (after a byte order mark and white space) is Logiqx XML, anything else
is tried as the clrmamepro text form; the extension is never looked at. A file that is neither (an empty file, another XML
document such as a `gamelist.xml`, a readme) is counted as "not a DAT file" and skipped.

- **Logiqx XML** (No-Intro, Redump, MAME-style): `<datafile><header><name>`, then `<game name>` / `<machine name>` (also
  `<software>`, `<resource>`) with `<description>` and `<rom name size crc md5 sha1>`; a `<rom>` at any depth inside an entry counts;
  `<disk>` is not a ROM. Comments, CDATA, a DOCTYPE with an internal subset, the five entities and numeric references are read.
- **clrmamepro text** (the libretro database): `clrmamepro ( name "..." ... )`, then `game ( name "..." description "..." rom ( name
  "..." size N crc X md5 X sha1 X ) )`; `machine` and `resource` blocks too. Words are bare or quoted with `\"` and `\\`; unknown keys
  and blocks are skipped.
- Both are **streaming** and give entries one at a time to a `DatEntrySink` (a virtual method, no callbacks): a block of the file
  is in memory, never the file. A damaged entry (no name, a block cut short, a stray `)`, a tag that ends the file) is skipped and
  counted; the entries read so far are kept; nothing throws.
- Hash text is case-insensitive hex. It is normalised to what the games store: lower case, CRC-32 8 digits (a shorter one is
  padded with zeros on the left), MD5 32, SHA-1 40. A value of another width or with other characters is dropped (the ROM stays).

### Why the XML reader is not the library's `XmlDocument`

Measured on a generated, made-up MAME-style file of 250 MB (137,460 machines, 1.37 million ROMs), Release, one process each
(`--phase dat-dom`, `--phase dat-stream`):

| Reader | Time | Peak working set |
|---|---|---|
| `XmlDocument::LoadFile` (pugixml DOM) | 3.1 s | 1,117 MB (867 MB with the document loaded) |
| `DatFileReader` (streaming) | 2.7 s | 6 MB (the process's baseline) |

The DOM needs about four times the file; the identification reads one file per worker thread, so a few big DATs at once would
need several gigabytes. `XmlDocument` is therefore used only by the tests, as an oracle: a test checks that the streaming reader
finds the same games and ROMs as the library's reader on a made-up file.

The tokenizer of the XML form is its own class, `XmlTagScanner` (`App/Src/Identify`), since stage 5: the reader of a MAME
`-listxml` file for the export's arcade dependencies (`Docs/Design/Export.md`) uses it too.

## Matching (`IdentifyPlanner`, pure, runs on a worker)

1. **What is wanted.** From the games in scope: their SHA-1, MD5 and CRC-32 (non-arcade systems) and, for an arcade system
   (`IsArcade` in the system table), the base name of the ROM file in lower case (`sf2.zip` -> `sf2`). A `DatReadTask` per file
   keeps only the entries that match one of these keys; every other entry is dropped as it is read. There is no index file and no
   database in memory: what is kept is about as large as the number of games.
2. **Candidates.** A non-arcade game is looked up by SHA-1, by MD5 and by CRC-32. An arcade game is looked up only by set name
   (against `game name` / `machine name`), and a non-arcade game never by name.
3. **Winner.** The user's DAT files before the libretro database; then the stronger match (SHA-1, then MD5, then CRC-32); then the
   file that sorts first (case-insensitive path; a file named twice counts once).
4. **CRC-32 needs the name.** A CRC-32 match is accepted only when the name agrees as well: the game's name or the name of its ROM
   file equals the entry's name or the name of the ROM in the entry, compared as the importer compares names (white space
   collapsed, lower case). The reason: the size that the hash covers (the uncompressed entry of a zip, not the zip) is not stored
   with the game, only in the ROM index of a source, which this service does not read (it is per source, in a place the user may
   not allow us to write; reading it would tie identification to hashing). 32 bits alone against a million entries are too few
   (about 1 in 4,000 unrelated games would match some entry), so the name stands in for the size. A game that was hashed has all
   three hashes, so this only matters for a DAT entry that has a CRC-32 and nothing else, and for hashes taken from a gamelist.
5. **The name.** For an arcade game the identified name is the entry's `description` ("Street Fighter II"), for any other game
   the entry's `name`, with its region and revision tags as it is ("Example Quest (USA) (Rev 1)").

## What is written on the game (`RetroGame`, group Identification, all read-only)

| Property | Meaning |
|---|---|
| `IdentifiedName` | the name the DAT gives the ROM; empty when unknown |
| `IdentifiedBy` | the name in the header of that DAT (else the file name) |
| `DumpStatus` | `Known` (found), `Unknown` (the game has hashes, or is an arcade game with a ROM file, and nothing matched), `NotChecked` (never identified, or no hashes: Compute Hashes first) |

- **The item name** is replaced by the identified name only when it is still the default name of its ROM file (the file name
  without the extension: `RomScanner::DefaultNameOfRomPath`, the function the scanner uses to make it), or when it is the name an
  earlier identification set (so a corrected DAT renames again), and never when the origin of the name is `User` or `Scraped`.
  The origin of a replaced name is recorded as `MetadataOrigin::Identified` (`MetadataOrigins["Name"]`), which the import treats like
  any origin that is not `Source`: a later Import Data or Update Metadata does not put the file name back. A name the user changes
  afterwards is theirs: it is not replaced again (`IdentifiedName` still follows the DATs).
- `Identified` is appended to `MetadataOrigin` (stored by name, never by number).
- Games that end with the same name (the same dump in two files, or a game already called so) all keep it: the project allows
  sibling games to share a name. The summary counts them ("N game(s) now share a name").
- A second run over the same DAT files plans nothing: no undo step, the document stays as it is.

## Running it

`IdentifyRunner` (pool, queue, document, stack, `IdentifyRequest{systems}`, table) in the pattern of the import runner: snapshot of the
games on the main thread (plain copies only), one worker task for the wanted keys and the file list, one task per DAT file on the
pool, one task for the plan, then the apply on the main thread in slices (default 100 ms) inside one transaction, so one undo step.
Cancel at any time before the last slice leaves the project as it was and not dirty; destroying the runner is safe at any point.
`IdentifyService::Run` is the synchronous form for tests and tools. The command `Retro.IdentifyGames` ("Identify Games") is in the
Collection menu after Compute Hashes and in the context menu of a system, under the modal progress dialog; the summary goes to
Output: per system identified / unknown / without hashes, files read, entries seen, damaged entries and problems. Without
`DatPaths` and `LibretroDatabasePath` the command writes one warning to the log and starts nothing.

## Performance

Generated, made-up data; Release; AMD Ryzen Threadripper 3970X (32 threads, so 31 workers); `RetroManagerSourcesPerf --phase identify`.
Assumption for the DAT volume: the libretro database is of the order of 150 to 300 MB of text with about a million entries in a few
hundred files; the generator writes 300 files (a third Logiqx XML, the rest clrmamepro text), 999,900 entries, 267 MB, 40,000 of
them naming one of the 50,000 games (every fifth game is in no DAT file).

| | Before tuning | After tuning |
|---|---|---|
| Wall time, first run (50,000 games, 25 systems) | 1.04 s | 1.04 s |
| of which the snapshot of the games, main thread | 0.112 s | 0.081 s |
| of which the keys to look for | 0.047 s, main thread | on a worker |
| Longest main-thread stall (start, or one slice) | 0.162 s | 0.104 s (one slice of 100 ms) |
| Peak working set (116 MB before the run) | 256 MB | 256 MB |
| Undo / redo of the whole run (one step, 50,000 games) | 0.28 s / 0.28 s | 0.27 s / 0.28 s |
| Repeat run (nothing to change) | 0.55 s | 0.59 s, no undo step, document unchanged |

The only tuning was to move work off the main thread at the start (the keys, and the derived names and normalised hashes per
game, are made on a worker); the stall is now the slice of the apply. Undo and redo are the document's one step over 200,000
property changes and cannot be sliced.

## Not done

- No DAT files are bundled and nothing is downloaded or looked up online.
- No parent/clone grouping (`cloneof`, `romof`) and no region choice: the name is the entry's name as it is.
- No mapping of DAT files to systems: every hash is looked up in all the files given (the cost is reading all the files, measured above).
- The size of the hashed content is not used (see "CRC-32 needs the name").
