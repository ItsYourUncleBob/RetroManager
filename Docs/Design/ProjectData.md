# Project data

This document describes the project data as built: the classes, how a project is stored, the system table, and
the load and save measurements. The reasons behind the model (what was merged from the two older tools and what
changed) are in `Docs/PlanningDocs/RetroManagerPlan.md`, section 5.

## The tree

Every class is a C++ class written with the library's `GD_*` macros, in `App/Src/Data`. A project is one tree:

```
RetroProject                         ProjectName, ScrapeCacheRoot
  Games (GamesData)                  fixed
    Games Config (GamesConfig)       fixed; the sources, in priority order; DatPaths, LibretroDatabasePath, MameListXmlPath, FbneoListPath
      RetroImageSource               a disk image file
      RetroFolderSource              a share folder or a plain ROM folder
        MetaDataMapEntry             gamelist tag mapping, under either source
    Systems (RetroSystems)           fixed
      RetroSystem                    own file; System (system-table id), IsIncluded, MaxGamesToKeep
        RetroGame                    one game
  Scraper (ScraperData)              fixed
    Scraper Config (ScraperConfig)   fixed; RegionPriority, DefaultSource, cache refresh, PixelcadeMarqueesPath
      ScraperSystemConfig            SpecificSystems (system ids; empty = all), Category
        ScraperGameConfig
          ScraperGameMediaConfig     a media slot: MediaType, Source, OutputTag, Priority, preferred dimensions
            ScraperGameMediaFallback, ScraperSystemMediaFallback, StaticFileFallback
          ScraperGameMixConfig       OutputTag, Mix -> MixImage
        ScraperSystemMediaConfig
          ScraperSystemMediaFallback, StaticFileFallback
    Scraped Data (ScrapedData)       fixed
      ScraperSystem                  own file; System -> RetroSystem
        ScraperGame                  Game -> RetroGame, ScreenScraperGameId, CacheName
          ScraperGameMedia           one cached media record
        ScraperSystemMedia
    Mixes (MixData)                  fixed
      Mix Media Sources (MixMediaSources)   fixed
        MixGameMediaSource, MixSystemMediaSource   (+ fallbacks)
      ScraperStaticImageConfig       ImagePath
      MixImage                       CanvasPixelSize
        MixLayer                     components Transform (MixTransform) and Display (MixDisplay)
          MixLayer, ImageClip, ImageResize, ImageTransform, embedded media sources
        MixImageFallback
          MixLayer
  Destinations                       fixed
    Destination                      Kind, RootPath, what to export, KeepDeviceState, LastExport
```

**Fixed** containers (`GD_CLASS_FIXED`) always exist exactly once: they are created with a new project, added
when a loaded file lacks them, and cannot be deleted, renamed, cut, copied or moved. Code may rely on finding
them. A fixed container's item name is the one its class gives it in `OnCreated()` (`Games`, `Games Config`,
`Systems`, `Scraper`, `Scraper Config`, `Scraped Data`, `Mixes`, `Mix Media Sources`, `Destinations`); the library
numbers it when a sibling has the name, and a loaded file keeps the names it has.

### Tree display

**Type names.** The user interface always shows the real class name (`RetroSystem`, `RetroGame`, `GamesData`,
`MixImage` ...) wherever it names a type: the property header, the Add Child menu, the status bar. There are no
display names for types (the earlier tools had them and they were confusing); the library has no such markup. An
item's *name* is a different thing and is shown as is.

**Columns.** The project tree has two columns at the right end of every row, declared in
`Views/RetroEditorExtensions` and answered by the data classes under the ids of `Data/Games/RetroTreeColumns.h`:

| Id | Content | Width | Tool tip |
|---|---|---|---|
| `included` | an X (icon `close`, colour `@Error`) on an item that is not effectively included; blank otherwise | 24, centred | Not included |
| `games` | the number of included games: on an included `RetroSystem` its own games with `IsIncluded` true; on `GamesData` the total over the included systems; blank elsewhere | 56, right-aligned | Included games |

**Excluded** means not *effectively included*: a system is effectively included when its `IsIncluded` is true; a game
when its own `IsIncluded` is true **and** its system is effectively included (every game of an excluded system is
excluded). An excluded item shows the X, its row text is dimmed (`IsDimmedInTree`) and it is inactive
(`IsActiveInTree` false). An excluded system shows no count.

**Hide Excluded.** The checkable command `Retro.HideExcluded` in the Collection menu turns the tree's inactive filter
on: excluded items and everything below them disappear (an excluded system with all its games, an excluded game).
The state is kept in the user settings (section `RetroManager`, `hideExcluded`) and applied when the editor starts.

**Counts.** `TreeCell` is called while painting, so the counts must be cheap. A system counts its direct children on
each call (a pass over its own games). The total on `GamesData` is cached in `RetroIncludedGamesCache`, which forgets it
on every change the document announces: `PropertyChanged` of an `IsIncluded` of a game or system (command, undo, redo,
`SetProperty`), `ObjectAdded` / `ObjectRemoving` of a game, system or `RetroSystems` (add, remove, move to another
system, undo and redo of those, load). Code that writes `IsIncluded` through the typed setter on an item that is already
in a project bypasses every notification of the library (no repaint, no dirty flag) and is not allowed; it must call
`GamesData::InvalidateIncludedCounts()`. Outside a document nothing is cached.

### Games side

- **Sources** (`RetroFilesSource`, abstract): `UseInImport`, `UseForRoms`, `UseForMetaData`, `UseForBios`,
  `MediaSearchPattern`, `MetaDataMode`, and `GameListIsComplete`, `SkipEntriesWithoutDescription` (what an import takes
  for a game, `Import.md`), `NeverWriteIntoSource` (nothing is written into the source; the ROM index is then kept
  beside the project) and `NewGamesNotIncluded` (a source of extra games such as ROM hacks, `Import.md`); the last four
  are off by default. Their order under Games Config is their priority.
- **`RetroSystem`**: the item name is the system's roms folder name; `System` holds the system-table id.
- **`RetroGame`**: the item's own name is the game name (the gamelist `<name>`); two games of a system may share
  a name. Groups of properties: selection (`IsIncluded`, `MakeFavorite`, `MakeKidGame`, `OurRanking`,
  `RomPath`), text metadata (description, rating, dates, people, genre, players, region ...), hashes (`Crc32`,
  `Md5`, `Sha1`, RetroAchievements values), identification (`IdentifiedName`, `IdentifiedBy`, `DumpStatus`: read-only,
  set by Identify Games, `Docs/Design/Identification.md`), device state (`IsFavorite`, `IsHidden`, `IsKidGame`, `PlayCount`,
  `LastPlayed`, `GameTime`), media paths (15 fixed ones plus `CustomMediaPaths`, tag to path), and 16 references
  `SourceFor...` to the source each file came from.
- `MetadataOrigins` (read-only dictionary, field name to `Source` / `Scraped` / `User` / `Identified`) records where a text
  field's value came from; a field not listed came from the source. Precedence when values meet: typed by the
  user, then scraped, then identified (a name taken from a DAT file), then the source gamelist.

### Scraper side

- The scraper does not keep its own copy of the games: `ScraperSystem` and `ScraperGame` refer to the
  `RetroSystem` and `RetroGame`. Deleting a game clears the reference (and undo restores it).
- `ScraperGame.CacheName` is the name the game's cache records were stored under, fixed at the first scrape, so
  that a later rename does not orphan cached media.
- `ScraperMedia` (base of game and system media): `SourceUrl`, `Crc`, `Region`, `StorageLocation`, `FileSize`,
  `Source`; game media add `MediaType`, `ConfigRef`, `Locked`, `HasAlternatives`.
- **Read-only properties.** `GD_ATTR_READONLY` is a rule of the user interface only (library: `GenericDataFramework.md`): the property panel's
  rows, the table cells and the selection binder refuse a write by the user; code (setters, `SetProperty`, commands, scrape, import, save and load) is
  not held back. The tagged properties: of a scraped media node `SourceUrl`, `Crc`, `Region`, `FileSize`, `Source`, `StorageLocation` (declared in `ScraperMedia`, so
  both derived classes), `MediaType` (both), `ConfigRef` and `HasAlternatives` (game media); `ScraperGame.Game` and `.CacheName`; `ScraperSystem.System`;
  of a game the hashes, the identification fields, the device state, `MetadataOrigins` and the `SourceFor...` references; `Destination.LastExport`.
  `Locked`, `ScreenScraperGameId` and the game's text metadata stay editable. `RetroReadOnlyTests.cpp` pins the complete set per
  class, so a tag added or removed fails the test until its table is changed on purpose. `HasAlternatives` is the rule of the Media tab icon as of the
  last scrape of the slot (`ScraperViews.md`).
- **Name-locked classes.** The user cannot rename the scraped nodes the program owns (`ScraperSystem`, `ScraperGame`, `ScraperGameMedia`,
  `ScraperSystemMedia`): the program names them and finds them by that name. They carry the library's `GD_NAME_READ_ONLY`, which is not inherited, so
  each concrete class has it; like `ReadOnly` it is a rule of the user interface only (the tree, the Name row and the table refuse a rename; scrape,
  import and commands still rename). `RetroNameLockTests.cpp` pins the set.
- Class derivation follows what may be a child of what, because the library accepts a child whose class derives
  from an allowed class: the media configuration, its fallbacks and the mix media sources are siblings under
  abstract bases (`ScraperMediaConfig` > `MediaFallback` > `GameMediaSourceConfig` / `SystemMediaSourceConfig`).

### Mixes

- A `MixImage` is a canvas (`CanvasPixelSize`) of `MixLayer`s; a `MixImageFallback` is an alternative canvas used
  when the main one cannot be resolved.
- A `MixLayer` shows media (`Kind = Media`, `MediaConfig` refers to a media configuration, or sources are
  embedded as children) or a solid colour (`Kind = SolidColor`, `FillColor`). Placement is the `Transform`
  component (`Pos`, `Anchor`, `Origin`, `Rotation`, `Scale`, `SizeMode`, `FitSize`); visibility, opacity and
  z-order the `Display` component.
- Image operations (`ImageClip`, `ImageResize`, `ImageTransform`) are children of a layer, applied in order.
- A marquee is an ordinary mix with `OutputTag = marquee`; Pixelcade marquees are a media source.

### Enums and stored integers

All enums are in `App/Src/Data/RetroEnums.h`. Four of them are written as integers into the scrape cache that
existing installations already have, so their order is fixed and only ever appended to: `GameImageMediaType`
(0..44), `SystemImageMediaType` (0..14), `MediaSource` (0 Unknown, 1 ScreenScraper, 2 LaunchBox, 3 Local,
4 Pixelcade) and `RegionEnum` (0..4). `App/Tests/RetroEnumsTests.cpp` pins every value.

## Files

A project is a folder:

```
MyCollection/
  MyCollection.rmproj                      RetroProject, configuration, mixes, destinations
  Systems/<system>.retrosystem.json        one per RetroSystem, its games inline
  Scraped/<system>.scrapersystem.json      one per ScraperSystem, its games and media inline
```

The format is the library's (`../GenericDataEditor/Docs/Design/DataFileFormats.md`): JSON, one record per
object with its type, id, name and properties; references are ids and are resolved across files. A save
rewrites only the files that hold a change, and removes the file of a deleted system.

The project file ends in **`.rmproj`** (`GD_PROJECT_EXTENSION(".rmproj")` on `RetroProject`; the library's default
is `.gddata.json`). It is still JSON. The Open and Save dialogs list only `.rmproj` files, and a folder is opened
by the `.rmproj` it holds. The own files of systems keep their `.retrosystem.json` / `.scrapersystem.json` names.

## The system table

`App/Assets/Data/Systems.json` lists the systems RetroManager knows. Per system:

| Field | Meaning |
|---|---|
| `Id` | The roms folder name (`snes`); this is what a project stores |
| `CacheId` | The integer the scrape cache uses for the system. **Never changed**; a new system gets the next free number. The first 39 reproduce the older tools' numbering and are pinned by a test |
| `DisplayName`, `Manufacturer`, `Category` | For display and grouping (`Console`, `Handheld`, `Computer`, `Arcade`, `Engine`) |
| `ScreenScraperId` | ScreenScraper's system id (several systems may share one) |
| `LaunchBoxNames` | LaunchBox platform names; the first is the one used to scrape, the rest are accepted when matching names |
| `PixelcadeId` | The prefix of the system's Pixelcade marquee files (`<PixelcadeId>-<game>.jpg`); empty when there are none. An id may itself contain a hyphen (`sega_sg-1000`), so files are matched by known prefix, not split at the first hyphen |
| `Extensions` | ROM file extensions, for scanning a plain folder |
| `IsArcade`, `UsesMameDeps` | Arcade naming rules; BIOS dependency chain of MAME / FBNeo sets |

`RetroSystemTable` (`App/Src/Systems`) loads and validates the file; `RetroSystemTableService` holds the table
loaded at start-up. The System property and the scraper configuration's system lists are edited with a picker
that shows "Display Name (id)"; `Collection > Add Systems...` creates a `RetroSystem` for each system ticked.

Values not confirmed against a device or the services: the systems after the first 39 (ids, ScreenScraper ids,
LaunchBox names), all `Extensions`, and the `PixelcadeId` of `gba`.

## Load and save performance

Plan 5.5 asks whether a project can be held as one object per scraped media record (`ScraperGameMedia` as a child of `ScraperGame`),
or whether those records must become a compact struct list on `ScraperGame`. This section records the measurement that answers it.

### How it was measured

`RetroManagerPerf` (`App/Tests/Perf`, built by CMake, not run by ctest) generates a project with `LargeProjectBuilder`
(`App/Tests/Support`), saves it to a scratch folder in the system temp folder (deleted afterwards unless `--keep`), loads it back in a child
process (so that the peak memory of the load is its own), changes one property of one game through `GDSetPropertyCommand` and the command
stack, saves again, and undoes the change. Output is plain lines `name: value unit`.

```
Build\Win64-Release\Bin\RetroManagerPerf.exe [--systems N] [--games N] [--media N] [--scraped-games N] [--keep] [--breakdown]
```

The default size is the full one (every game scraped); `--scraped-games N` gives only the first N games of each system a `ScraperGame` with its media (the realistic shape below uses 125). `--breakdown` adds a timer breakdown of the load (see below) and takes much longer in Debug.

### The generated project

| | Count |
|---|---|
| Systems (`RetroSystem` and `ScraperSystem`, ids from the system table) | 40 each |
| `RetroGame` | 50,000 (1,250 per system; ~75 properties, 400-character description, 16 media/source paths, hashes, 2 source references) |
| `ScraperGame` | 50,000 (one per game, `Game` reference to its `RetroGame`) |
| `ScraperGameMedia` | 300,000 (6 per scraped game: URL, CRC, region, storage location, size, `ConfigRef` to a media slot) |
| Objects after load (incl. project, containers, configuration) | 400,099 |
| References (`Game`, `System`, `SourceFor...`, `ConfigRef`) | about 450,000 |

All names and texts are made up ("Game 01234").

| Fact | Value |
|---|---|
| Files on disk | 81 (the project file, 40 `Systems/*.retrosystem.json`, 40 `Scraped/*.scrapersystem.json`) |
| Total size on disk | 378,707,069 bytes (361 MiB) |
| Largest file | 5,654,141 bytes (a scraper system file, 1,250 games and 7,500 media records) |
| Files rewritten when one game's description changes | 1 of 81 (saver outcome and file modification times agree) |
| Files rewritten by a save with no change | 0 |

### Timings

Development machine: AMD Ryzen Threadripper 3970X 32-Core Processor, Windows 11, MSVC. Release is the median of three runs; Debug is
**one** run, because a full-size Debug run takes about 20 minutes with the breakdown (about 10 minutes without it), too long to repeat.

| Step | Release (median of 3) | Debug (1 run) |
|---|---|---|
| Build the project in code | 3.2 s | 42.3 s |
| Full save: plan (serialize every file, compare) | 4.4 s | 148.2 s |
| Full save: write 81 files | 3.5 s | 40.0 s |
| Full save, total | 8.0 s | 188.2 s |
| **Load** | **6.5 s** | 298.4 s |
| Peak process memory during the load | **4,308 MB** | 10,195 MB |
| Process memory after the load | 3,043 MB | 5,106 MB |
| Save plan, nothing changed | 1.4 s | 14.7 s |
| **Save after changing one property of one game** (plan + write) | **3.0 s** (1.4 + 1.6) | 33.8 s (15.9 + 17.9) |
| The change through the command stack / its undo | under 1 ms / under 1 ms | under 1 ms / under 1 ms |
| Peak memory of build + full save | 2,902 MB | 4,998 MB |

The three Release runs agree within 5 % on every line (load 6.32 - 6.61 s, one-change save 3.02 - 3.07 s, peak memory within 1.3 MB).
Undo restores the value; the document then plans one file for rewriting.

### Assessment against the targets

| Target (Release) | Result | |
|---|---|---|
| Load <= 10 s | 6.5 s | met |
| Save after one-game change <= 2 s | 3.0 s | **missed** |
| Peak memory <= 2 GB | 4.3 GB (3.0 GB once loaded) | **missed** |

The condition that plan 5.5 gives for the fallback ("the load-everything loader is too slow") is not met: loading is fast enough. The two missed
targets are about cost per object, not about the child-item layout of the files themselves.

### Where the time goes

**Load, 6.3 s in the run that was broken down** (`--breakdown`, built from the loader's public pieces, so the figures are close but not exact):

| Part | Time |
|---|---|
| Read and parse 81 files on 16 threads (one thread: 2.8 s reading + 2.3 s parsing) | 0.64 s |
| Create the objects from the parsed records (one file after the other; references to objects in other files are resolved while this runs) | 2.7 s |
| Register the tree in the document's indexes and index every reference | 0.50 s |
| Mark the whole tree saved (every property's original value is kept for dirty tracking) | 1.5 s |
| Everything else (attaching, ordering children, post-load, announcing the objects) | about 1.0 s |

**One-game-change save, 3.0 s.** Only one file is written, and writing it is cheap. The cost is two walks over all 400,000 objects: the
plan checks every object for a dirty property (1.4 s, the same as a plan with nothing changed), and executing the plan marks the whole
document saved (1.5 s, the same as the MarkSaved figure above), which together account for 2.9 of the 3.0 s. Serializing and writing the one
file is about 0.15 s.

**Memory.** 3.0 GB resident after the load is about 7.6 KB per object. Part of it is the last-known text of all 81 files that the document keeps
(361 MB); the rest is the objects, each holding its property values plus the original value of every property for dirty tracking
(a `RetroGame` has about 75 properties). The 1.3 GB between the resting size and the 4.3 GB peak is the loader holding the text and the parsed JSON
of all 81 files at once before creating any object.

### What the compact fallback would change

The same program with `--media 0` (50,000 games and 50,000 scraped games, no media records; one Release run) gives the lower bound for the
fallback of plan 5.5, because the media would still have to be read, held and written:

| Release | 300,000 media items (measured) | no media records (measured) | difference |
|---|---|---|---|
| Size on disk | 361 MiB | 164 MiB | 197 MiB |
| Load | 6.5 s | 2.7 s | 3.8 s |
| Memory after load / peak | 3,043 / 4,308 MB | 1,498 / 2,102 MB | 1,545 / 2,206 MB |
| Save after one-game change | 3.0 s | 1.4 s | 1.7 s |

A compact struct list would keep some of that difference (the media text still has to be parsed and stored, about 100 MB as structs, and the
files stay the same size). My estimate, not a measurement: load about 3.3 - 4 s, resting memory about 1.6 GB, peak about 2.3 - 2.5 GB, one-game-change save
about 1.5 s. That would meet the save target, but **not** the memory target on its own, because even with no media at all the peak is 2.1 GB: the
50,000 games and their scraper games account for 1.5 GB resting.

Where the larger savings would come from is the library (`GenericDataEditor`, not changed here):

- the plan's per-object dirty scan and the whole-document `MarkSaved` after a save could be per file (the document already tracks changed files),
  which would take the one-game-change save to about 0.2 s without changing the data layout;
- the loader could release each file's text and parsed JSON once its objects are created, which would remove most of the 1.3 GB above the
  resting size.

### Decision

Media records stay child items; the compact fallback is not used. The save time and the memory were brought down by two changes in the library
(save cost that follows what changed, and change tracking that keeps a backup only of a property that was written), measured below.

## Measurements after the library changes

The sections above are the **first measurement** (shape A, before any library change). The library (`GenericDataEditor`, built into this
repository's binaries from the sibling working copy) was then changed twice, and the same program was run again each time on the same
machine (AMD Ryzen Threadripper 3970X 32-Core Processor, Windows 11, MSVC, Release, median of three runs, peak and resting memory taken in
the child process that does the load):

1. **After the library's save/load cost fix**: the save plan and the marking after a save work per file instead of per object, the loader
   releases each file's JSON as soon as its objects exist, and the loaded text is kept once.
2. **After lazy change tracking**: an object keeps a backup of a property only after the property is written, so a loaded object holds no
   copy of its values, and the end-of-load pass and the "is the document dirty" check no longer walk every property of every object.

### Two shapes

| | A: every game scraped (the original shape) | B: the typical working size |
|---|---|---|
| `RetroGame` | 50,000 (40 systems x 1,250) | 50,000 (40 systems x 1,250) |
| `ScraperGame` | 50,000 | 5,000 (the first 125 games of each system) |
| `ScraperGameMedia` | 300,000 (6 per scraped game) | 30,000 (6 per scraped game) |
| Objects after load | 400,099 | 85,099 |
| Command line | `RetroManagerPerf.exe` | `RetroManagerPerf.exe --scraped-games 125` |
| Total size on disk | 378,707,069 bytes (361 MiB) | 177,070,007 bytes (169 MiB) |
| Files (one-change save rewrites 1 of them) | 81 | 81 |

**Shape B is the typical working size**: about 50,000 imported games, of which a few thousand are selected and scraped. Shape A is the
worst case that the first measurement used and is kept to show the headroom.

### Shape A (50,000 games, all scraped, 300,000 media records)

| Release, median of 3 | First measurement | After the save/load cost fix | After lazy change tracking |
|---|---|---|---|
| Load | 6.5 s | 5.53 s | **4.10 s** |
| Peak process memory during the load | 4,308 MB | 2,104 MB | **934 MB** |
| Process memory after the load (resting) | 3,043 MB | 2,083 MB | **878 MB** |
| Save plan, nothing changed | 1.4 s | under 1 ms | under 1 ms |
| Save after changing one property of one game (plan + write) | 3.0 s | 0.107 s (0.085 + 0.021) | **0.087 s** (0.083 + 0.005) |
| Full save (plan + write of all 81 files) | 8.0 s | 7.61 s | **5.08 s** (4.44 + 0.63) |
| Peak memory of build + full save | 2,902 MB | 2,366 MB | 1,206 MB |
| Files rewritten by the one-change save | 1 | 1 | 1 |

### Shape B (50,000 games, 5,000 scraped, 30,000 media records)

| Release, median of 3 | After the save/load cost fix | After lazy change tracking |
|---|---|---|
| Load | 2.12 s | **1.52 s** |
| Peak process memory during the load | 1,010 MB | **547 MB** |
| Process memory after the load (resting) | 1,008 MB | **402 MB** |
| Save plan, nothing changed | under 1 ms | under 1 ms |
| Save after changing one property of one game (plan + write) | 0.100 s (0.081 + 0.019) | **0.087 s** (0.082 + 0.005) |
| Full save (plan + write of all 81 files) | 3.54 s | **2.59 s** (2.28 + 0.31) |
| Peak memory of build + full save | 1,156 MB | 548 MB |
| Files rewritten by the one-change save | 1 | 1 |

(The first measurement did not include shape B.) The three runs of each configuration agree within a few percent (load within 0.4 s of each
other, peak memory within 3 MB, except the resting memory of shape B, which varied by 12 MB). The Debug figures of the first measurement
were not repeated.

### Assessment against the targets (shape B, and shape A as the worst case)

| Target (Release) | Shape B | Shape A | |
|---|---|---|---|
| Load <= 10 s | 1.52 s | 4.10 s | met, with room |
| Save after a one-game change <= 2 s | 0.087 s | 0.087 s | met |
| Peak memory <= 2 GB | 547 MB | 934 MB | met, also for the worst case |

All three targets are met for the typical size and for the worst case, which the first measurement missed on two of three. What is left
of the memory is the objects themselves (every property value of every loaded object) and the last-known text of the 81 files that the
document keeps for the save comparison (361 MB in shape A, 169 MB in shape B). The one-change save is the serialisation and comparison
of the one file that changed; a full save is dominated by serialising every file.

The decision of the first measurement (keep child items for media) stands, and the compact fallback is not needed to meet the targets.
