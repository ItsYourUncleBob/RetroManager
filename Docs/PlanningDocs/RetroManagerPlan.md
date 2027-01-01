# RetroManager Implementation Plan

Status: **final plan, 2026-12-21.** The user answered all interview questions; the answers are recorded in section
12 and reflected throughout. Implementation has not started.

Written 2026-12-21. Companion document: `SourceSurvey.md` (facts about the existing code; read it first). Section
and class names in *italics after "from"* point at the existing implementation each piece is ported from; those
projects are the main source of the design.

## 1. Goal

One application, **RetroManager**, replaces BatoceraManager and RetroScraper. One project describes which systems
and games go into a curated collection and which media is scraped and generated for each game, and exports the
result to any number of destinations: a local staging folder or the roms folder of a Batocera, Knulli, RetroBat or
Recalbox system, including updating a destination in place.

It is built on the SDL3-based GenericData library instead of Qt, in two new MIT-licensed repositories:

| Repository | Folder (under the same root, e.g. `C:\UncleBobGitHub`) | Contents |
|---|---|---|
| **GenericDataEditor** | `GenericDataEditor` | The generic data-editing library and UI toolkit, its tests, and the sample application **TestDataEditor** |
| **RetroManager** | `RetroManager`, beside it | Everything specific to RetroManager. Depends on GenericDataEditor |

The code is **replicated** from TableTop Tools and RetroTools. The copies are independent from then on; no attempt
is made to keep them in step with their origins.

### In scope

- Everything BatoceraManager and RetroScraper do today that is listed in section 4 and the stages.
- Reading, browsing and extracting from `.img` files.
- Using the existing RetroScraper scrape cache without rescraping.
- Export and "export new" to a local folder or a mapped roms folder, updating in place.

### Out of scope

- Creating `.img` files and etching disks (`BatoceraImageWriter`, `Ext4Writer`, `BatoceraEtcher`, `EtcherUtils`,
  the etch dialogs).
- The code generator and data-description pipeline (`DDProcessor`, the C# libraries, `*.gddesc.json`).
- Perforce.
- ES-DE targets (no target available to test against). Section 6 says where a per-destination profile would go.
- RetroThemer.
- Shader-processed images (`ShaderProcessedGameImageConfig`, `ShaderEffectImageOp`, `ShaderProcessor`): never
  used, and librashader is MPL-2.0 / GPL-3.0, which the repository's licence rule excludes.
- Shipping top-game lists in the repository: the existing lists are of unknown provenance and stay local files.

## 2. Decisions

| # | Decision | Status |
|---|---|---|
| D1 | The library is copied from TableTop Tools (newer than `C:\GitHub\GenericDataEdit`). It is a branch: both copies develop independently, the TableTop copy is never published, and GenericDataEditor's licence names **ItsYourUncleBob** (Q2) | decided (Q1) |
| D2 | Perforce is removed from the library; deleting an item deletes its file | decided (Q3) |
| D3 | RetroManager finds the library as a sibling folder by **relative** path (`../GenericDataEditor`), overridable with the CMake variable `GENERIC_DATA_EDITOR_ROOT`; no submodule. No absolute path appears in any tracked file (the root is `C:\UncleBobGitHub` on one machine and `J:\UncleBobGitHub` on others) | decided (Q4) |
| D4 | SDL3 and SDL3_ttf (with FreeType and HarfBuzz) are downloaded by a pinned `Tools/FetchDependencies.ps1` into an ignored `External/`; small libraries are vendored in `Src/ThirdParty/`. CMake never downloads | decided (Q5) |
| D5 | FreeType (FTL) and the Inter and JetBrains Mono fonts (SIL OFL 1.1) are accepted; their licence files ship with them | decided (Q6) |
| D6 | New dependencies: pugixml (MIT), miniz (MIT), stb_image / stb_image_write / stb_image_resize2 (public domain / MIT) | decided (Q7) |
| D7 | Windows x64 only for now; MSVC, Ninja, CMake >= 3.28, C++23; same conventions as TableTop Tools | decided (Q8) |
| D8 | The existing scrape cache folder is used in place, in its existing binary format, readable and writable by both the old RetroScraper and RetroManager. A copy for development and verification is in `D:\RetroManager\ScraperCache` | decided (Q9) |
| D9 | Old `.batoceraproj` and `.scraperproj` files can be imported once into a new project (late stage). The real projects are on another machine; the user runs that step there | decided (Q10) |
| D10 | A `Destinations` branch is added to the project tree (section 5.4) | decided (Q12) |
| D11 | Export merges into an existing `gamelist.xml`, keeping device-side fields, and deletes only files recorded in a manifest written by an earlier RetroManager export. When favourite or kid-game flags differ, **the device wins** | decided (Q13) |
| D12 | ROM sources may be plain folders with no `gamelist.xml` (the user's new sources have none); RetroManager scans by extension, computes the hashes once and keeps them in an index file in the source folder, and identifies games by hash (section 5.6) | decided (Q14) |
| D13 | The system list is a data file, not a C++ enum; the integer ids stored in the cache are kept. User-defined custom systems with local images are a last, low-priority stage | decided (Q20) |
| D16 | No shader-processed images | decided (Q11) |
| D17 | Text metadata, videos and manuals are scraped as well as taken from sources | decided (Q15, Q16) |
| D18 | All marquee handling (Pixelcade marquees, generated marquee strips) moves to the scraper and mix side; nothing marquee-specific remains on the games side | decided (Q17) |
| D19 | Batocera, Knulli, RetroBat and Recalbox destinations share one layout (`roms/<system>/`, `gamelist.xml`, `media/<tag>/`): the user deploys the same output to all of them unchanged. Knulli and Recalbox are unverified by this project | decided (Q19) |
| D20 | Top-game lists stay outside the repository (`D:\RetroManager\TopGameLists` on the development machine); the folder is an application setting | decided (Q18) |
| D21 | Stage order as proposed; device exports are not run until scraped media is part of export (stage 9) | decided (Q21) |
| D22 | Games are also identified offline from DAT files (No-Intro / Redump style XML: CRC, MD5, SHA1 and size to a canonical name). The user supplies their own DAT files; none is ever added to the repository. Done as the first step of stage 4 (moved there from stage 6: the names are what top-list matching needs), matching against the hashes that Compute Hashes stores | decided by the user, 2026-12-24 |
| D23 | The libretro database is an optional second offline identification source, used after the user's DAT files. The user downloads it once and points the application at it; it is never added to the repository | decided by the user, 2026-12-24 |
| D24 | Order of identification: offline sources first (DAT files, libretro database), for every imported game, so that names display well and match the top lists. ScreenScraper comes last and only for games that are included in a build: a resumable cache-fill job (progress dialog, cancel, resume) asks once per included game not yet in the cache, in a scope the user chooses, stays inside the account's limits as read from the API, and remembers "not found" answers. Full metadata is wanted only for included games | decided by the user, 2026-12-24 |
| D25 | A destination is always a folder (a local folder or a mapped share); the application never writes into a disk image. Images are read only, as sources. | decided by the user (2026-12-26) |
| D26 | The trial export of stage 5 goes to a folder under `LocalFiles/` (ignored by git) that the user named; development and test code writes nowhere else outside temporary folders, and never to a real collection or device. | decided by the user (2026-12-26) |
| D27 | The two BIOS data files of the old tool (`batocera_system_bios.tsv`, `mame_deps.tsv`) are not added to the repository. The console BIOS list is read at run time from `bios/readme.txt` of the user's own Batocera source, and arcade dependencies from a MAME `-listxml` file the user supplies; without that file arcade games are exported without their dependency sets, with a warning. | decided by the user (2026-12-26) |
| D28 | LaunchBox is a second source of text metadata (description, release date, developer, publisher, genre, players, community rating) beside ScreenScraper, read from the `Metadata.xml` already in the scrape cache. Which source is used follows the same choices as for images (`ImageSource`: Any, ScreenScraperFirst, LaunchBoxFirst, ScreenScraperOnly, LaunchBoxOnly): a project default, which a system configuration can override. With a "first" choice the second source fills only the fields the first left empty. Built in stage 10; stage 6 keeps the LaunchBox index open to these fields. | decided by the user (2026-12-27) |
| D29 | Mix pictures are files only at a destination. They are composed live, in memory, wherever the application shows them (the Mix tab, the Media tab), and composed by the export straight to the destination; the destination's manifest records the tag of the mix (layout and source pictures) the file was made from, so an export composes only the pictures whose tag changed. There is no `Generated` folder beside the project, no index of generated pictures and no Regenerate command (stage 8 had built them; removed in stage 9). | decided by the user (2026-12-28) |
| D30 | There is one Export Data command. It compares everything against the destination and its manifest, updates only what differs and removes what no longer belongs, with the plan dialog for review. Export New Data (the same, but trusting the manifest without looking at the destination) is removed; no 'rewrite everything' option for now. Export Metadata Only and Export Gamelists stay. | decided by the user (2026-12-28) |
| D31 | Sources are read-only inputs with minimal game lists: one 1g1r-style collection is to feed many projects and destinations, each configured its own way. A source's `gamelist.xml` holds only what suits all of them (the identity of a game and generally appropriate descriptive text), never favourites, kid-game flags, play state or media. RetroManager never changes a source's `gamelist.xml`; the "Write Gamelist To Source" command of section 5.6 was built in stage 10 and removed again. Writing identification results (a game found by hash at ScreenScraper) back into a source's game list is wanted but deferred to a separate design task, which starts when the user makes the 1g1r collection available | decided (user, 2026-12-29) |
| D32 | The ScreenScraper developer credentials are never in the repository. They are compiled into a program at build time from a git-ignored header (`Tools/MakeDevCredentials.ps1` writes it). The project owner builds their own into the programs they release publicly; anyone who builds their own version supplies their own, from their own ScreenScraper developer account. A build without them works and reports ScreenScraper as not configured. Reading them at run time was considered and not chosen | decided (user, 2026-12-30) |
| D33 | The 1g1r collection is read only for RetroManager, except that a command may fill in missing checksums. Additional files are told from games by checks and per-source settings, not by a missing description. ROM hacks and homebrew are a second source whose games arrive not included. Details: `CollectionAsSource.md` | decided (user, 2026-12-31) |
| D14 | A project is a folder. Each system's games and each system's scraped data are stored in their own files | decided here (section 5.5) |
| D15 | Names: library keeps the `GD` / `GDE` / `DD` prefixes; RetroManager classes use the names in section 5 without a prefix, in the folder layout of section 3.2 | decided here |

## 3. Repositories

### 3.1 GenericDataEditor

```
GenericDataEditor/
  CLAUDE.md, README.md, LICENSE, .gitignore, .clang-format
  CMakeLists.txt, CMakePresets.json
  Src/
    GenericData/{Core,Json,Description,Model,Serialization,Ui,Editor}/   from TableTop Libraries/Cpp/GenericData
    Net/                                                                 from TableTop Libraries/Cpp/Net
    ThirdParty/{yyjson,doctest,lunasvg,plutovg,md4c,stb,pugixml,miniz}/  vendored, README.md records versions and licences
  Apps/
    TestDataEditor/            sample application with hand-written marked-up test classes
  Tests/
    {Common,Core,Json,Description,Model,Serialization,Ui,Editor,Net,Fixture,Gate,Expected}/
  Assets/
    Fonts/{Inter,JetBrainsMono}/, Icons/, Themes/, Keymaps/, README.md
  Tools/
    Build.ps1, HeadlessCheck.ps1, FetchDependencies.ps1
  External/                    ignored: SDL3, SDL3_ttf (downloaded)
  Build/                       ignored: build output per preset
  Docs/
    Design/                    GenericDataFramework.md, DataFileFormats.md (brought over after review)
    PlanningDocs/, Tasks/, CompletedTasks/
  LocalFiles/                  ignored
```

Its `CLAUDE.md` carries the C++ tool conventions from TableTop's `CLAUDE.md` (section 2.7 of the survey) and the
same Docs / task workflow and version-control rules as RetroManager's `CLAUDE.md`. Nothing about the game, Unreal
or Perforce is copied.

### 3.2 RetroManager

```
RetroManager/
  CMakeLists.txt, CMakePresets.json
  App/
    Src/
      RetroManager/            Main.cpp, application class, menus, commands
      Data/                    the project data classes (section 5): Games/, Scraper/, Mix/, Destinations/
      Systems/                 system table
      Sources/                 file-source interface, folder source, disk image (Gpt/, Ext4/)
      GameLists/               gamelist.xml reader and merging writer
      GameNames/               title matcher, LaunchBox name index
      Import/, Curation/, Export/, Bios/
      Scraper/                 Cache/, ScreenScraper/, LaunchBox/, scrape job, ranking
      Imaging/                 mix compositor, image operations, generated images
      Views/                   image browser, game view, mix editor, scrape view, dialogs
    Assets/
      Data/                    Systems.json, batocera_system_bios.tsv, mame_deps.tsv
      Icons/                   application-specific icons
    Tests/                     doctest tests and small made-up sample data (never real ROMs or media)
  Tools/                       Build.ps1, data generation scripts (GenerateBatoceraBiosData.py, GenerateMameDeps.py)
  Build/                       ignored
```

`App/Tests` and `Tools` are additions to the layout in `CLAUDE.md`; update its table when they are created.

Layering inside `App/Src`: everything except `RetroManager/` and `Views/` is UI-free and builds into a static
library `RetroManagerCore` that the tests link. This is the main structural correction to the old code, where the
window classes held the import, filter, marquee and scrape orchestration logic.

## 4. Feature inventory

What RetroManager must do, where it comes from, and the stage that delivers it.

| Feature | From | Stage |
|---|---|---|
| New / open / save project, undo / redo, tree, properties, table, docking, options, themes | GenericDataEditor | 1, 2 |
| Define systems in a project; system table | `BatoceraPlatform`, `RetroEnums::PlatformEnum`, `ScreenScraperSystemMap`, `LaunchBoxPlatformMap` | 2, 3 |
| ROM / BIOS / media sources: `.img` files, share folders, plain ROM folders | `BatoceraImageRef`, `BatoceraShareRef`, `BatoceraFileSource`; plain folders are new | 3 |
| Browse an image: tree, search, preview, extract file / folder | `BatoceraImageBrowser`, `DIInfoView`, `DriveBar`, `BatoceraRomExtractor` | 3 |
| Import games, import new games, prune missing, update metadata | `BatoceraManagerWindow` import code, `GameListReader` | 3 |
| ROM hashing (CRC32, MD5) for plain folders | `RomHasher` (disabled today) | 3 |
| Filter by top-games list, max games, ranking order | `BatoceraManagerWindow` filter code, `GameTitleMatcher`, `LaunchBoxNameIndex` | 4 |
| Include / exclude, favourites, kid games, low-rated exclusion, counts, tree badges, hide excluded | `BatoceraManagerWindow`, `BatoceraTreeCustomizer` | 4 |
| Destinations; Export Data, Export Metadata Only, Export Gamelists (D30) | `BatoceraRomsExporter`, `BatoceraExportDataWorker`, `GamelistWriter`, `BatoceraWriteDest`; destinations, merge and manifest are new | 5 |
| BIOS export (console table, MAME / FBNeo dependency chain) | `BatoceraBiosExporter`, `BatoceraBiosData` | 5 |
| Scraper configuration (systems, media slots, fallbacks, regions, preferred dimensions) | `ConfigData.h` | 2 (data), 6 |
| Scrape cache compatibility | `MediaCacheStore`, `ScreenScraperCacheStore`, `LaunchBoxMetadataIndex` | 6 |
| ScreenScraper and LaunchBox scraping, account dialog, progress view, scrape report | `ScraperManager`, `ScraperWorker`, `ScreenScraperClient`, `ScrapeView`, `ScreenScraperAccountDialog` | 6 |
| Game view, alternatives, local images, lock, bulk classify, missing-media badges | `GameView`, `GameMediaCellWidget`, `AlternativesController`, `GameAlternativesDialog`, `BulkClassifyDialog`, `AddLocalMediaDialog`, `RetroScraperTreeCustomizer` | 7 |
| Cache maintenance: verify, update ScreenScraper cache, re-evaluate best matches, repair storage locations | `ScraperManager` | 7 |
| Mixes: compositor, image operations, mix editor, generated images, stale regeneration | `MixData.h`, `MixCompositor`, `ImageOps`, `MixEditorView`, `ProcessedImageGenerator` | 8 |
| Marquees: Pixelcade marquees as a scraper source; generated marquee strips as a mix with fallback | `BatoceraMarqueeUtils`, `BatoceraManagerWindow` marquee code | 8 |
| Scraped and mixed media, with source media, in export | `MediaPublisher` | 9 |
| Scraping of text metadata, videos and manuals | new | 10 |
| Import of old project files | new | 10 |
| Custom (user-defined) systems with local images | new | 11 |

## 5. Project data

All classes are hand-written C++ using the `GD_*` macros (survey 2.2). Class names follow the tree given in the
request. A reference is a `GD_REFERENCE`; the library keeps references valid across delete and undo.

### 5.1 Tree

```
RetroProject                              GDProject root
  GamesData                               container
    GamesConfig                           was BatoceraConfig
      RetroImageSource                    was BatoceraImageRef   (.img file)
      RetroFolderSource                   was BatoceraShareRef   (share folder or plain ROM folder)
        MetaDataMapEntry                  under either source
    RetroSystems                          container
      RetroSystem                         was BatoceraSystem     (own file)
        RetroGame                         was BatoceraGame
  ScraperData                             container
    ScraperConfig                         was RetroScraperConfig
      ScraperSystemConfig                 was RetroScraperSystemConfig
        ScraperGameConfig                 was RetroScraperGameConfig
          ScraperGameMediaConfig          was RetroScraperGameMediaConfig
            ScraperGameMediaFallback      was GameMediaFallback
            ScraperSystemMediaFallback    was SystemMediaFallback
            StaticFileFallback
          ScraperGameMixConfig            was RetroScraperGameMixConfig
        ScraperSystemMediaConfig          was RetroScraperSystemMediaConfig
          ScraperSystemMediaFallback
          StaticFileFallback
    ScrapedData
      ScraperSystem                       was RetroScraperSystem (own file)
        ScraperGame                       was RetroScraperGame
          ScraperGameMedia                was RetroScraperGameMedia
        ScraperSystemMedia                was RetroScraperSystemMedia
    MixData
      MixMediaSources
        MixGameMediaSource, MixSystemMediaSource   (+ fallbacks)
      ScraperStaticImageConfig            was RetroScraperStaticImageConfig
      MixImage
        MixLayer                          components MixTransform, MixDisplay; children: MixLayer, image operations, embedded sources
        MixImageFallback
          MixLayer
  Destinations                            container, new
    Destination                           new
```

Properties of each class are those listed in the survey (3.1 for the games side, 4.1 for the scraper and mix
side), with the changes below.

### 5.2 Changes on the games side

- **`BatoceraPlatform` goes away.** A system is in the project when a `RetroSystem` exists for it. "Add Systems..."
  picks from the system table (section 6) and creates the `RetroSystem` items; `RetroSystem` gets a `System`
  property (system table id).
- **`RetroProject`** keeps `ProjectName`, and gains what was per-project in RetroScraper: `ScrapeCacheRoot` (was
  `ImageCacheRoot`). `LaunchBoxDataPath` is dropped (it is `{ScrapeCacheRoot}/LaunchBox`). **All marquee
  properties leave the games side** (`PixelcadeMarqueesSourcePath`, `UsesHighResMarquees`,
  `CreatedMarqueesSourcePath`, the systems' `PixelcadeID` / `PixelcadeMarqueePath`, the games'
  `PixelcadeMarqueePath` / `GeneratedMarqueePath`); see 5.7. `ReferenceGameLocationRoot` and `OutputGameLocationRoot` are dropped:
  the games come from `GamesData` and the output goes to a `Destination`.
- **Sources**: `UseForBoot` and `UseForShare` are dropped (image building only). `RetroFolderSource` gains
  `HasGameLists` behaviour by detection: a folder with a `gamelist.xml` is read as today, otherwise scanned.
  BIOS files are taken from any source with a new `UseForBios` flag (was implied by the share donor).
- **`RetroGame`**: unchanged in content, except that the 16 `SourceImageFor...` references become references to
  the source items, and `ContentHash` is dropped. `Crc32` and `Md5` are filled by hashing when the gamelist has
  none.

### 5.3 Changes on the scraper side

The old RetroScraper kept its own list of systems and games, synchronised from a roms folder ("Update From Game
Lists"). In RetroManager the games already exist as `RetroGame`s.

- **`ScraperSystem` and `ScraperGame` keep their place in the tree but no longer duplicate game data.**
  `ScraperSystem` holds a reference to its `RetroSystem`; `ScraperGame` holds a reference to its `RetroGame` and
  drops `RomPath`, `GameName`, `Crc32`, `Md5` (read through the reference). `ScreenScraperGameId` stays on
  `ScraperGame`; when `RetroGame.ScreenScraperId` is set it is used first.
- They are created and removed automatically: a `ScraperGame` exists for every *included* `RetroGame` of a system
  that a `ScraperSystemConfig` covers. Excluding a game does not delete its `ScraperGame` (so locked picks
  survive a later re-include); deleting the `RetroGame` does. The commands "Update From Game Lists" and "Remove
  Duplicate Entries" disappear.
- **Cache key**: the cache stays keyed by (system id, game name). The name used for a game that has
  none yet is chosen from the cache (`ScrapeCacheNames::Choose`): the exact `RetroGame.Name` if the cache holds
  it, else the one cache name of the same system that is the same title without region and version tags, else the
  game's own name. Existing cache entries are found this way even though imported names carry tags the old
  RetroScraper's names did not. Arcade systems match exactly only.
- **Cache name**: `ScraperGame` gains `CacheName`, the game name its cache records were stored under, fixed when
  the game is first scraped. Renaming a game later (by hand or by scraped metadata) therefore does not orphan its
  cached media, which it does in the old tool.
- **Media precedence at export**, per game and gamelist tag: (1) a `ScraperGameMixConfig` or
  `ScraperGameMediaConfig` with that `OutputTag` that resolves to a file; (2) media found in the sources
  (`RetroGame` media paths, as today). The same rule covers videos and manuals once they are scraped (stage 10).
- **Text metadata precedence**, per field: a value typed by the user, then the scraped value (ScreenScraper or
  LaunchBox, in the order chosen, D28), then the source gamelist value. `RetroGame` records per field where its value came from.
- `ShaderProcessedGameImageConfig` and `ShaderEffectImageOp` are not ported.

### 5.4 Destinations (new)

`Destination` properties:

| Property | Meaning |
|---|---|
| Name | e.g. "Arcade cabinet", "Staging folder" |
| `Kind` | `LocalFolder`, `Batocera`, `Knulli`, `RetroBat`, `Recalbox`; supplies defaults and labels only, the output layout is the same for all (section 6) |
| `RootPath` | For `LocalFolder` and Batocera-like kinds, the folder that contains `roms` and `bios` (e.g. a mapped `\\BATOCERA\share`); for RetroBat its install folder |
| `ExportRoms`, `ExportBios`, `ExportMedia` | What this destination receives |
| `KeepDeviceState` | Keep play count, last played, game time, hidden, favourite and kid-game values found in the destination's gamelist (default on). The project's `MakeFavorite` / `MakeKidGame` are applied only to games new to the destination; where the two differ on an existing game the device value stays |
| `LastExport` (read-only) | Time and summary of the last export |

Export commands act on the selected `Destination` (or ask which). The record of what was written lives **at the
destination**, in `<root>/.retromanager/Manifest.json` (per file: relative path, size, modification time, source
identity), so that a destination copied elsewhere or exported from another machine still knows its own content.

### 5.5 Project files

A project is a folder (the GenericData loader loads a folder tree):

```
MyCollection/
  MyCollection.rmproj                         RetroProject, configs, mixes, destinations
  Systems/<system>.retrosystem.json           one per RetroSystem, games inline       (GD_OWN_FILE)
  Scraped/<system>.scrapersystem.json         one per ScraperSystem, games and media inline (GD_OWN_FILE)
```

A collection can hold tens of thousands of games and several media records per game. Per-system files keep saves
small (only touched files are rewritten) and diffs readable. Stage 2 measures load and save time on a synthetic
project of 50,000 games and 300,000 media records; if the load-everything loader is too slow, the fallback is to
make `ScraperGameMedia` a compact struct list on `ScraperGame` instead of child items.

### 5.6 Plain ROM folders and hashing

The user's new sources are folders of ROMs with no `gamelist.xml`; destinations always have one.

- A folder source is scanned per system using the extensions in the system table. Each ROM gets CRC32, MD5 and
  SHA1, computed once on worker threads: of the file, or of the single entry when it is a zip with one entry
  (the convention ScreenScraper matches on). Arcade sets are identified by set name, not hash.
- The hashes are kept in `<source>/.retromanager/RomIndex.json` (relative path, size, modification time,
  hashes), so the same source is not rehashed in a later project. A file is rehashed only when its size or time
  changes. If the source is read-only the index is kept beside the project instead.
- Until metadata is scraped (stage 10), such a game's name is its file name without extension; that is also
  what top-list matching (which already strips region and revision tags) and the scrape cache name use.
- ScreenScraper identifies the game from the hashes. The ScreenScraper game id is stored on the game, after
  which lookups use the id.
- A `gamelist.xml` is **never** written into a source folder (D31): the index file serves the purpose without
  pretending to be front-end data. How a shared 1g1r source should be marked up for RetroManager, including
  writing identification results back to it, is a separate design task that has not started.

### 5.7 Marquees

BatoceraManager's marquee code predates RetroScraper. In RetroManager a marquee is ordinary scraped / mixed
media:

- **Pixelcade becomes a scraper source.** `ScraperConfig` gains `PixelcadeMarqueesPath` (a local folder of
  `<pixelcadeId>-<rom>.jpg|png` files). The media source choice gains Pixelcade, matched by the system's
  Pixelcade id (in the system table) and ROM base name, then by title (`GameTitleMatcher`), with low-confidence
  matches listed for review. A match is recorded as a local-file media record (cache source `Local`, as the old
  cache has no Pixelcade value).
- **The generated marquee is a mix.** A `MixImage` whose canvas is the marquee display size (the user's
  displays are 1920x360, which is also what BatoceraManager's code wrote; the canvas size is set per mix) with
  one layer showing the Pixelcade or scraped marquee, and a `MixImageFallback` that composites the logo over
  fanart, screenshot or a colour when no marquee exists. A `ScraperGameMixConfig` with `OutputTag = marquee`
  publishes it.
- This needs one thing mixes do not have today: a solid-colour layer (listed as deferred in the old mix plan).
- The "wheel stands in for marquee when there is no marquee screen" rule becomes configuration: simply do not
  define a marquee output.

## 6. Systems and destination kinds

**`App/Assets/Data/Systems.json`** replaces `PlatformEnum`, `ScreenScraperSystemMap`, the two LaunchBox platform
maps and RetroThemer's name table. Per system: `Id` (stable string, the Batocera folder name: `snes`),
`CacheId` (the old enum integer, **never changed**, new systems get new numbers), `DisplayName`,
`ScreenScraperId`, `LaunchBoxName`, `Extensions` (for plain-folder scans), `Category`, flags (`IsArcade`,
`UsesMameDeps`, ...). The first 40 entries reproduce the old enum exactly (survey 4.2). Special ROM layouts
(daphne, scummvm, m3u) stay code, keyed by `Id`.

A system table entry also carries `PixelcadeId`. Custom systems (stage 11) are further entries read from a
user file beside the application settings, with no ScreenScraper or LaunchBox id.

**Destination kinds.** Batocera, Knulli, RetroBat and Recalbox all take the same output: `<root>/roms/<system>/`
with `gamelist.xml`, `media/<tag>/`, and `<root>/bios/`. The user has deployed BatoceraManager output to all of
them without modification, so there is **one layout and one gamelist dialect**. `Destination.Kind` only supplies
defaults and labels (how `RootPath` is described, whether device state is kept). Per-kind overrides (system
folder names, tags a front end ignores) can be added to a small `DestinationProfiles.json` if a real difference
is ever found; none is built up front. Batocera and RetroBat can be checked on the development machine; Knulli
and Recalbox are unverified by this project. ES-DE, which does differ, would be the first real profile.

## 7. Cross-cutting design

### 7.1 Additions the library needs

RetroManager needs things the library lacks (survey 2.4, 2.8). They are generic, so they go into
GenericDataEditor, each in the stage that first needs it, each with tests and a TestDataEditor demonstration:

| Addition | Needed by stage |
|---|---|
| Real file delete on save (replaces the Perforce path) | 1 |
| `FindAssetsRoot` in the library; a way for an application to add its own asset folders on top of the library's | 1, 2 |
| Worker threads: a small pool plus a thread-safe "run on the main thread" queue; jobs that own workers and report progress / cancel; more than one job at a time | 3 |
| `GDImage` (CPU bitmap, RGBA8): decode from file or memory (PNG, JPEG, BMP, GIF, WebP if a permissive decoder is acceptable), encode PNG / JPEG, resize, premultiplied compositing, rotate | 3 (decode), 8 (the rest) |
| Drawing an in-memory image; an asynchronous thumbnail cache used by the grid view and image cells | 3 |
| HTTP: follow redirects, download to file with progress (needed for videos), decompression, connection reuse, plain `http://` | 6 |
| XML read / write (pugixml wrapper) | 3 |
| A canvas widget with pan / zoom and selectable, draggable, resizable, rotatable items | 8 |
| OS file drag and drop | 7 |

### 7.2 Threads

Model and UI stay on the main thread (library rule). Long work (import, hashing, export, scraping, compositing)
runs as a job with worker threads that never touch the model: the job takes a snapshot of what it needs on the
main thread, workers produce results, and the job applies them to the model on the main thread inside one
transaction (one undo step). This mirrors `ScraperManager` / `ScraperWorker`.

### 7.3 Safety

- No development or test code writes to a real collection or device (`CLAUDE.md`). Tests use temporary folders
  with small made-up files; a tiny ext4 test image is generated by a script, not taken from a real system.
- Export never deletes a file it did not write (manifest), shows a summary of what it will add, replace and
  remove before acting on a device destination, and writes `gamelist.xml` atomically after backing up the
  existing one.
- The scrape cache: a `MediaCache.dat` that cannot be read is never overwritten; saves are atomic; a lock file
  stops two processes writing the same cache.
- ScreenScraper developer credentials stay out of the repository (git-ignored local header, as today); without
  them ScreenScraper is disabled and LaunchBox still works.

### 7.4 Tests

Every stage adds doctest tests for its UI-free code and extends the headless check. Stage exit requires the
library's and RetroManager's tests to pass with `Build.ps1 -Test`.

## 8. Stages

Each stage ends with something runnable that shows the stage's work, and a task document in `Docs/Tasks/` of the
repository concerned. Sizes are rough: S about a session, M several, L many.

### Stage 1 - GenericDataEditor library and TestDataEditor (L)

Goal: the library builds and passes its tests in its own repository with no Perforce, code generator or
ScreenPlay, and a sample application proves the whole editing path with hand-written classes.

1. **Repository skeleton**: layout of 3.1, `CLAUDE.md`, `LICENSE`, `.gitignore`, presets, `Tools/Build.ps1`.
2. **Copy** `GenericData/*`, `Net`, the needed `ThirdParty` libraries, `Tests/{Common,Core,Json,Description,
   Model,Serialization,Ui,Editor,Net,Fixture,Gate,Expected}`, `Assets/{Fonts/Inter,Fonts/JetBrainsMono,Icons,
   Themes,Keymaps}`, `Build/*.ps1`. Trim the CMake files to these targets. `Tools/FetchDependencies.ps1` for SDL3
   and SDL3_ttf (D4). **Checkpoint: everything builds and the copied tests pass before anything is cut.**
3. **Remove Perforce** (survey 2.6): `GDProjectFiles`, `GDSerializer`, `GDProjectSaver`,
   `GDProjectVersionControl`, `GDEEditorOptions`, `GDEDocumentManager`, `GDEPerforceRefresher`,
   `GDEEditorApplication`, `GDEDrawListCheck`. `GDProjectSaver::DoDelete` deletes the file. Read-only marking in
   the tree follows the file's read-only attribute. Add tests: delete an own-file item, save, reload, it is gone;
   undo before save keeps the file.
4. **Remove the description-file path**: `GDArtefact.cpp`, `GDDynamicObject.*`, `GDEDescriptionLoader`, the
   `--description` / `--no-fixture` options, the `*.gddesc.json` scan. Rewrite the fixture classes that existed
   only in `Fixture.gddesc.json` (`Spawner`) in C++ markup so the expected UI recordings change as little as
   possible; regenerate the rest with `HeadlessCheck.ps1 -WriteExpected` and review the differences.
5. **Clean up for publication**: organisation name (settings folder) becomes an application option with no
   default; user agent; comments that cite internal documents or ScreenPlay; ScreenPlay tokens in themes; fixture
   entries in the icon remap. `FindAssetsRoot` moves into the library. Decide per module whether `Ui/Graph`,
   `Ui/Audio`, gamepad input and the Markdown viewer stay (recommended: keep Markdown for help, drop Graph and
   Audio if they detach cleanly).
6. **TestDataEditor** (`Apps/TestDataEditor`): replaces the old `Apps/GenericDataEditor` harness. A small
   made-up data set (the existing fixture: project, levels, enemies, loot) that exercises every property type and
   widget, children, owned objects, references, components, own-file classes. New / open / save, undo / redo,
   copy / paste, history, table and tree. The headless check uses it.
7. **Docs**: `Docs/Design/GenericDataFramework.md` and `DataFileFormats.md` brought over and corrected for the
   cuts; `README.md` with build steps; `Assets/README.md` and `Src/ThirdParty/README.md` with licences.

Exit: `TestDataEditor.exe` runs; create, edit, save, reload, undo / redo all work; all module tests and both
headless gates pass; a search of the repository finds no Perforce, ScreenPlay, DDProcessor or company references.

### Stage 2 - RetroManager shell and project data (M)

Goal: `RetroManager.exe` opens, and the whole project tree of section 5 can be created, edited, saved and loaded.

1. Build setup (D3), `Main.cpp`, application class on `GDEEditorApplication`, application icon and name,
   settings folder, application asset folder on top of the library's.
2. All data classes of section 5 in `App/Src/Data`, with groups, tooltips, widgets, icons, allowed children,
   name rules, own-file rules (5.5), create-completers for the fixed containers (a new project gets `GamesData`,
   `GamesConfig`, `RetroSystems`, `ScraperData`, `ScraperConfig`, `ScrapedData`, `MixData`, `MixMediaSources`,
   `Destinations`).
3. `Systems.json` and its loader; a system-picker property widget.
4. Tests: every class round-trips; reference fix-up; the 50,000-game performance measurement (5.5) with the
   result recorded in `Docs/Design/`.
5. `Docs/Design/ProjectData.md`: the data model as built. Update `CLAUDE.md` (language, layout, conventions).

Exit: a project with systems, hand-made games, a full scraper configuration, a mix and destinations can be built
in the UI, saved, reopened and is identical; undo / redo across all of it.

### Stage 3 - Sources, image browser and import (L)

Goal: point at `.img` files or folders and import all games for the project's systems.

1. Library: worker pool and main-thread queue; `GDImage` decode; in-memory image drawing and thumbnail cache;
   XML wrapper (7.1).
2. `Sources`: port `BatoceraFileSource`, `BatoceraShareFiles`, `ContentSource`, `MemFileTree`, `ImageFile`,
   `GptTable` (read), `Ext4Reader`, `Ext4Structs`, `Ext4Geometry`, `DeferredExt4ContentSource`,
   `BatoceraDiskImage` (read paths only) from Qt types to `std`. Fix the group-descriptor offset for 1 KB blocks
   and follow symlinks or report them. Tests against a generated miniature image.
3. Image browser panel (from `BatoceraImageBrowser`, `DIInfoView`, `DriveBar`): partition bar, lazy tree,
   search, image preview, Export File / Export Directory. Opened from a `RetroImageSource`.
4. `GameLists`: reader (from `GameListReader`).
5. Plain-folder scan by `Systems.json` extensions; hashing (from `RomHasher`, with miniz): CRC32 and MD5 of the
   file, or of the single entry of a zip, run on workers with progress; results cached by path, size and time.
6. Import commands as UI-free services with jobs (from `BatoceraManagerWindow`): Import Data, Import New Games,
   Prune Missing Games, Update Metadata, Import Game IDs Only; matching rules and media resolution
   (`ResolveMediaForGame`, `ResolveMediaByPattern`, `BatoceraMediaKinds`, `ValidateMetaDataMaps`) as today.
   Each import is one undo step.

Exit: a new project with two sources (an image and a folder) imports several systems; games appear with
metadata and source media; the image can be browsed and files extracted.

### Stage 4 - Curation (M)

Goal: bring each system down to the wanted games.

0. Offline identification (D22, D23), before top-list filtering: read the user's DAT files (No-Intro / Redump style XML through the
   library's reader), then the libretro database when the user has set its folder; index by CRC, MD5, SHA1 and size; match the
   hashes stored on the games (Compute Hashes, stage 3); fill the game name and mark known good dumps. The user chooses which
   DAT folder or file belongs to which system. Nothing is bundled and nothing goes online. Top-list matching then works on these
   names.
1. `GameNames`: port `GameTitleMatcher` (the one matcher; the older fuzzy matcher is not ported) and
   `LaunchBoxNameIndex` / `LaunchBoxPlatformMap` (platform names from `Systems.json`; own index cache format).
2. Filter By List File (list format unchanged), `MaxGamesToKeep`, `OurRanking`; **undoable** this time; a result
   dialog listing unmatched list entries and low-confidence matches.
3. Include / Exclude All, order alphabetically / by ranking, low-rated exclusion (thresholds and the publisher
   list become options), favourites and kid-game commands, counts, Hide Excluded, tree badges (from
   `BatoceraTreeCustomizer`) through `GDEProjectTreeDecorator`.
4. A games table for a system (the library's table panel) with sortable columns for ranking, rating, included.

Exit: filter a system with a top-games list, see included counts, adjust by hand, undo.

### Stage 5 - Destinations and export (L)

Goal: the collection reaches a staging folder or a mapped device and can be updated in place. After this stage
RetroManager replaces BatoceraManager.

1. `Destination` handling and the manifest (5.4).
2. Export planner (UI-free): from project + destination + manifest + what is on the destination, produce a plan
   of files to add, replace, keep and remove. A file is unchanged when size and modification time match the
   manifest (hash when in doubt). Removal only of manifest files that are no longer wanted.
3. ROM collection (from `BatoceraGame::CollectRomArtifacts`: daphne, scummvm, m3u, sibling folder), system-root
   text files, source media, videos, manuals (from `BatoceraRomsExporter`).
4. Merging gamelist writer (from `Lib\GameLists\GameListWriter` and `App\Utils\GamelistWriter`): update or add
   the project's games, remove games RetroManager removed, keep unknown elements and (when `KeepDeviceState`)
   device-side fields (the device wins on favourite and kid-game flags, D11); write `SortName`; atomic with
   backup.
5. BIOS (from `BatoceraBiosExporter`, `BatoceraBiosData`; the two TSV data files and their generator scripts).
6. Commands: Export Data (everything the plan wants, removing only manifest files), Export Metadata Only, Export Gamelists
   (an Export New Data command was built here and removed in stage 9, D30); a plan summary dialog; progress, cancel at file level,
   copy failures reported and the export marked failed.
7. Tests on temporary folders, including: unknown files and saves under `roms` survive; device play state
   survives; a second export with no changes copies nothing; removing a game from the project removes its files.

Exit: export a project to a local folder, change the project, Export Data updates it in place; the same
project exported to a second destination. Checked by looking at the folder structure and reading the
`gamelist.xml` files; **no export to a real device in this stage** (the user runs device exports from stage 9).

### Stage 6 - Scraper core and cache (L)

Goal: scrape all configured images for the project's games using the existing cache.

0. Offline identification (D22, D23) is done in stage 4 and comes before any ScreenScraper work. ScreenScraper is used last, for
   included games only (D24).
1. Library: HTTP additions (7.1).
2. Qt binary stream reader / writer (the `QDataStream` subset in survey 4.2) and the three stores:
   `MediaCacheStore`, `ScreenScraperCacheStore`, LaunchBox index. A command-line tool `CacheDump` that prints a
   cache. **First task of the stage: verify the format against the cache copy in `D:\RetroManager\ScraperCache`**
   (read every record of every file, write to a new file, read back, compare; then the user opens a rewritten
   copy with the old RetroScraper). A first look on 2026-12-21 confirmed the headers and first records
   (`MediaCache.dat`: 'RMCX', version 4, 40,501 records; `ScreenScraperCache/*.dat`: 'RSSC', version 4;
   big-endian, UTF-16 strings with byte lengths, null string `0xFFFFFFFF`). Add the safety rules of 7.3. Work only
   on the copy until the user says otherwise.
3. `ScreenScraperClient`, error classification (`SSError`), media type and region tables
   (`ScreenScraperSystemMap`), user login in Windows Credential Manager (same target name as today, so the stored
   login is reused), developer credentials header.
4. `LaunchBoxMetadataIndex` (download, unpack with miniz instead of external `tar`, index).
5. Scrape job (from `ScraperManager` + `ScraperWorker`): request building per fallback level, candidate
   gathering, dimension peek and ranking (`RankDimensionCandidates`), download, cache and model update, retry
   passes, `Locked` respected, scrape report; request-per-minute throttling added. Automatic `ScraperGame`
   maintenance (5.3) and `CacheName`. Hash-based identification for games from plain folders (5.6). Keep each
   ScreenScraper game-info response as a file under `ScreenScraperCache/Raw/` (ignored by the old tool) so that
   stage 10 can take text metadata, video and manual entries from it without asking again.
6. UI: Scrape (all / system / game), Scrape System Images, ScreenScraper Account dialog, a scrape progress
   panel (from `ScrapeView`).
7. Cache-fill job (D24): for the included games in the chosen scope (project, system or selection) that are not in the cache, one
   ScreenScraper lookup each; under the progress dialog, cancellable, resumable; thread count and requests per minute and per day
   come from `ssuserInfos.php`, never from a fixed number; a "not found" answer is cached. The user believes their paid account
   allows about 6 threads and 50,000 requests a day (unverified); about 5,000 included games then fit in one day or less.
8. Tests with the fake HTTP client and recorded made-up responses.

Exit: with the cache copy, a project's systems scrape with no downloads for media already cached; new media
downloads into the cache; the scraped tree and scrape report show the result; `CacheDump` shows the new records.

### Stage 7 - Scraper views (M-L)

1. Library: OS file drag and drop.
2. Game view panel (from `GameView`, `GameMediaCellWidget`): the selected game's slots as image cells, system
   media mode, thumbnail size, missing-media state.
3. Alternatives (from `AlternativesController`, `GameAlternativesDialog`): view, select, make preferred, use a
   local image, lock.
4. Bulk Classify (from `BulkClassifyDialog`, `ImageLoadWorker`); Add Local Media.
5. Missing-media tree badges by priority (from `RetroScraperTreeCustomizer`).
6. Maintenance commands: Verify Media Cache, Update ScreenScraper Cache, Re-evaluate Best Matches. Repair
   Cross-Game Storage Locations is not ported (user, 2026-12-27): it repaired data left by a bug of the old tool
   that RetroManager's projects never had.

Exit: pick alternatives and local images for games, bulk-classify a system, badges show what is missing.

### Stage 8 - Mixes and marquees (L)

1. Library: `GDImage` compositing, resize, rotate, encode; canvas widget (7.1).
2. `Imaging`: `MixCompositor`, layout (`ComputePlacedLayout`), image operations (clip, resize, transform),
   solid-colour layers, generated-image staleness (`ProcessedImageGenerator`; own tag scheme). Pixel tests
   against small reference images.
3. Mix editor panel (from `MixEditorView`): layer placement on the canvas, preview system and game pickers, fit /
   centre / 1:1.
4. Mix previews in the game view, composed live. (As first built this stage also wrote the pictures to a `Generated` folder beside the
   project, with Regenerate commands; that was removed in stage 9, D29.)
5. Marquees (5.7): the Pixelcade source with its match review list (from the Gather Pixelcade Marquees code and
   `BatoceraMarqueeUtils`); a marquee mix with fallback as a template for new projects.

Exit: define a mix, see it for any game in the editor; a marquee mix shows the Pixelcade marquee where one
exists and the composite elsewhere.

### Stage 9 - Media in export (M)

Goal: one export writes ROMs, BIOS, gamelists and all media. From here the user exports to real devices.

1. Export planner takes scraped slots and mixes by the precedence of 5.3 (from `MediaPublisher`): copy to
   `media/<tag>/<media name>.<ext>`, compose the mixes during the export (D29), write the gamelist tags.
2. Fix the old collisions: the same ROM stem in different subfolders, and two configurations with one
   `OutputTag` (reported before export starts).
3. A later export covers media: a slot whose pick, mix definition or source image changed is rewritten; media
   for removed slots is removed through the manifest.
4. Tests as in stage 5, with media.
5. With the user: first export to a real device share, on a destination they choose.

Exit: the full workflow of the request, from new project to an updated device, in one application.

### Stage 10 - Metadata, videos, manuals, legacy import, polish (L)

1. Text metadata from ScreenScraper (name, description, rating, release date, developer, publisher, genre,
   players, region, family) and from LaunchBox (`Metadata.xml`: name, description, release date, developer,
   publisher, genre, players, community rating) into `RetroGame`, with the per-field precedence of 5.3. Which
   source is asked, and in which order, is a setting with the same values as for images (D28): a project default
   (`ScraperConfig`), overridable per system; with a "first" choice the second source fills only fields the first
   left empty; `Any` means ScreenScraper first. `RetroGame` records the source of each field. Scrape Metadata
   commands. ("Write Gamelist To Source" was dropped, D31.)
2. Videos and manuals as scraped media: new media types (ScreenScraper `video`, `video-normalized`, `manuel`),
   downloaded to file, published to `videos/` and `manuals/` as today's sources are. The old tool never scraped
   either. New type ids are appended after the existing 45. (The plan was to check first that the old RetroScraper
   tolerates unknown ids in `MediaCache.dat`; the user does not expect to use RetroScraper again (2026-12-28), so
   that check is dropped.) Video preview in the game view is optional (no video playback exists in
   the library); showing the file with "open in default player" is enough.
3. Import Legacy Project: read `.batoceraproj` and `.scraperproj` (JSON, survey 3.1 and 4.1) into a new project,
   matching scraper games to games by ROM path, keeping inclusion, ranking, locked picks and local images;
   shader configurations are reported and skipped. Built and tested against small made-up project files written
   from the survey's format notes; the user runs it on the machine that has the real projects and reports
   problems.
4. RetroBat check on the development machine; `Docs/Design/Destinations.md`.
5. Help pages (Markdown viewer), README with screenshots made from made-up data, licence notices, a release
   build script.

### Stage 11 - Custom systems (S-M, low priority, last)

For systems no scraper knows, such as the fictional console built in the RetroConsole repository.

1. User-defined system table entries (folder name, display name, extensions; no ScreenScraper or LaunchBox id)
   in a user file; they receive cache ids from a reserved high range so they never collide with future built-in
   systems.
2. Local media for such a system: a folder convention (`<folder>/<Type>/<romStem>.<ext>`) used as a scraper
   source, plus the existing per-slot "use local image" and static-file fallbacks, so the system's games take
   part in mixes like any other.
3. Hand-edited text metadata is already possible; add import of a hand-written `gamelist.xml` as the metadata
   source.

### Stage 12 - Games on a device that the project does not have (future, not designed)

Asked for by the user (2026-12-31). The reverse of an export: a device may hold games that were added to it by hand or by
another tool.

1. A command on a destination reads its game lists and ROM folders, without writing anything there, and lists the games that are
   not among the project's included games. It tells two cases apart: the game is in the project but not included, or the
   project does not know it.
2. The user ticks games to include. A game the project knows is included. For one it does not know, the file must first come from
   somewhere: a source that has it, or a copy from the device into a folder source. Which of these, and where the copy goes,
   is to be decided in the design.
3. Matching uses the import's rules (ROM path, ids, hash, name) and its checks for files that are not games.

## 9. Risks

| Risk | Mitigation |
|---|---|
| The cache format is confirmed only for headers and first records | First task of stage 6 reads every record of the cache copy and round-trips it before any write path touches a real cache |
| Appending media types (video, manual) may confuse the old RetroScraper sharing the cache | No longer a concern: the user does not expect to use RetroScraper again (2026-12-28), so the check and the separate cache file are not needed |
| Games from plain folders have no metadata until stage 10 | Names come from file names, which top-list matching handles; if this proves limiting, stage 10 step 1 can move directly after stage 6 |
| The library loads a whole project at once; very large collections may load slowly | Measured in stage 2 with a fallback data layout (5.5) |
| Cutting Perforce and description files breaks many expected-output tests | Build and pass tests before cutting; cut in two separate steps; review regenerated expected files |
| The UI toolkit lacks pieces the old Qt views relied on (canvas editor, async images, drag and drop) | Listed in 7.1 and scheduled in the stage that needs each |
| Much old logic lives in window classes and is Qt-typed throughout | Port into UI-free services with tests; do not translate the window classes line by line |
| Knulli and Recalbox cannot be verified | The user reports the Batocera layout works on both unchanged; stated as unverified in the documentation |
| The library is branched from a private depot | The user's decision (Q2): the branch carries the ItsYourUncleBob licence; no internal documents, names or unrelated code are copied (stage 1 step 5 and its exit check) |
| Writing to a live device | Manifest-only deletion, plan summary, gamelist backup, tests on temporary folders only |

## 10. How to run a stage

- One task document per stage (or per numbered step for the L stages) in `Docs/Tasks/` of the repository being
  changed, named `YYYY-MM-DD-short-name.md`, kept current while working.
- Port by reading the old class named in the stage, writing the new UI-free class with tests, then the UI.
- Library work for a stage is done and tested in GenericDataEditor first, then used from RetroManager.
- At the end of a stage: tests pass, the exit demonstration is shown to the user, design documents and `CLAUDE.md`
  are updated, the task document moves to `Docs/CompletedTasks/` once the user agrees.

## 11. Things noticed in the old code that this plan deliberately changes

- Export New Data deleting every file it did not write, and comparing by size only.
- Gamelists regenerated from the project, losing device play state and `SortName`.
- Top-list filtering and favourites edits that bypass undo.
- Two LaunchBox parsers, two gamelist writers, two fuzzy matchers.
- An unreadable `MediaCache.dat` being overwritten; no cache lock.
- Games with an empty description being dropped on import (kept as a per-source option, default as today,
  because it is how BIOS and device sets are skipped).

## 12. Interview answers (2026-12-21)

All questions are answered; nothing is open.

| # | Question | Answer |
|---|---|---|
| 1 | Copy the library from TableTop Tools, ignore the older GenericDataEdit repository? | Yes; TableTop is the latest |
| 2 | Copyright holder for GenericDataEditor | ItsYourUncleBob. It is a branch of the TableTop code; nothing from TableTop itself is published; both continue independently |
| 3 | Remove Perforce; deleting an item deletes its file | Yes |
| 4 | Library as a sibling folder | Yes, as long as the path is relative (the root is `J:\UncleBobGitHub` on other machines) |
| 5 | Download SDL3 / SDL3_ttf by pinned script, vendor small libraries | Yes |
| 6 | Accept FreeType (FTL) and the OFL fonts | Yes |
| 7 | pugixml, miniz, stb image libraries | Yes |
| 8 | Windows only for now | Yes |
| 9 | Keep the existing cache format, shared with RetroScraper | Yes. A copy is in `D:\RetroManager\ScraperCache` |
| 10 | Import old project files | Yes, late; the projects are on another machine where the user will run it |
| 11 | Shader-processed images | Drop; never used |
| 12 | Destinations branch | Yes |
| 13 | Merge gamelists, delete only what an earlier export wrote | Yes; the device wins on kid-game and favourite flags |
| 14 | ROM folders without `gamelist.xml` | New sources have none; identify by hash; writing an index (or a gamelist) into the source to avoid rehashing is acceptable. Destinations always have gamelists |
| 15 | Scrape text metadata | Yes; also scrape videos and manuals, since `.img` sources will be used less |
| 16 | Videos and manuals | Scrape them too |
| 17 | BatoceraManager features | Keep as proposed, drop image creation and etching. Pixelcade marquees and composited marquees move wholly to the scraper / scraper configuration side. Marquee displays are 1920x360 (first given as 1080x360, corrected by the user) |
| 18 | Top-game lists | In `D:\RetroManager\TopGameLists` (37 lists, agent-generated, provenance uncertain); not for the repository |
| 19 | Knulli / Recalbox | No device to check. Same `roms` and `gamelist.xml` organisation as Batocera / RetroBat; BatoceraManager output has worked on them unmodified |
| 20 | Systems as a data file | Yes. Later, low priority and last: custom systems (e.g. the RetroConsole fictional console) with local files standing in for scraped images so they can use mixes |
| 21 | Stage order | As proposed. No device export until scraped media is in export; earlier export stages are checked by reading the output folder and gamelists |
