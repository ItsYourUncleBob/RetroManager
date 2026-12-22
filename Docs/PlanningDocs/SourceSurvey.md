# Source Survey

Survey of the existing code that RetroManager is built from, made 2026-12-21 by reading source only (nothing was
built or run). It records the facts the implementation plan (`RetroManagerPlan.md`) relies on, so that a later
session does not have to repeat the survey. Where the survey and the code disagree, the code wins.

## 1. Source projects

| Name used here | Location on the development machine | What it is |
|---|---|---|
| **RetroTools** | `C:\GitHub\RetroTools` | Qt 6 repository holding BatoceraManager, RetroScraper, RetroThemer and their libraries |
| **TableTop Tools** | `C:\IdolMindsGames\TableTop\Tools` | The SDL3-based GenericData library and editor (Perforce). Source of the new `GenericDataEditor` repository |
| **GenericDataEdit** | `C:\GitHub\GenericDataEdit` | Older seed of the GenericData library (git, MIT). TableTop Tools grew from it and is newer. Reference only |

RetroTools layout (build output under `x64/` and `qt/moc` ignored):

| Path under `Src\` | Lines | Contents |
|---|---|---|
| `Apps\BatoceraManager` | ~9,700 | `BatoceraManager.cpp` (2,710 lines, holds much business logic), `Model`, `Utils`, `Views` |
| `Apps\RetroScraper` | ~24,700 | `Model\{Cache,Config,Mix,Scraped}`, `Scrapers` (10.6k: `ScraperManager` 3.9k, `ScraperWorker` 3.9k, `LaunchBoxMetadataIndex` 1.1k), `Scrapers\ScreenScraper`, `Views` (5.7k) |
| `Apps\BatoceraRomExtractor` | 225 | Console tool: extract `/roms` from an image |
| `ToolLibs\BatoceraUtilsLib` | ~13,000 (4.5k is miniz) | `Ext4`, `Gpt`, `FileModel`, `FileUtils`, `GameLists`, `GameNames`, `Hashing`, `EtcherUtils`, `RetroEnums.h` |
| `ToolLibs\GDECommonLib`, `GDEDataEditorLib` | ~32,500 | The old Qt data-editor framework (replaced by GenericDataEditor); also `ImageOps`, `SceneEditor` |
| `ToolLibs\GDEImageProcessingLib` | 539 | `ShaderProcessor` (librashader, OpenGL 3.3) |

Useful RetroTools documents: `Docs\RetroToolsMediaLocations.md`, `Docs\AddingNewPlatform.md`,
`Docs\MixRestructuringImplementationPlan.md` (historical; trust the code),
`Src\Apps\BatoceraManager\Plans\DestinationBatoceraDiskImage.md`.

## 2. TableTop Tools: the GenericData library

Paths relative to `Tools\Source`.

### 2.1 Modules

| Module (`Libraries\Cpp\...`) | Target | Purpose | Depends on | Files / lines |
|---|---|---|---|---|
| `GenericData\Core` | `GDCore` | Value, type handlers, signals, log, error, JSON value, string and file utilities, unique id | - | 59 / 6,317 |
| `GenericData\Json` | `GDJson` | JSON parser | Core, yyjson | 2 / 166 |
| `GenericData\Description` | `GDDescription` | Run-time reflection: `GDMacros.h`, `GDClassRegistry`, `DDClass`/`DDProperty`/`DDEnum`, `DDWidgetTable`, `GDArtefact.cpp` (JSON descriptions) | Core, Json | 18 / 4,048 |
| `GenericData\Model` | `GDModel` | Objects, document, commands, undo, references, selection, file layout | Description, **Perforce** | 66 / 5,766 |
| `GenericData\Serialization` | `GDSerialization` | Loader, serializer, save planner, command log | Model, **Perforce** | 32 / 4,149 |
| `GenericData\Ui` | `GDUi` | Widget toolkit | Core, Json, SDL3, SDL3_ttf, lunasvg, md4c | 282 / 43,854 |
| `GenericData\Editor` | `GDEditor` | Editor shell, panels, property rows, project tree | Ui, Serialization | 152 / 20,883 |
| `Net` | `GDNet` | HTTP client (WinHTTP), secret store (Windows Credential Manager), fakes | Core | 16 / 819 |
| `Perforce` | `GDPerforce` | p4 command-line wrapper and fake | Core, Json | 41 / 2,966 |
| `Tests` | - | doctest tests, one exe per module (also ScreenPlay's) | - | 448 / 101,633 |
| `Apps\GenericDataEditor` | - | One `Main.cpp`; a test harness that links the test fixture and ScreenPlay data | Editor, Perforce | 1 / 319 |

Not wanted: `Apps\DDProcessor` and `Libraries\CSharp` (code generator), all `ScreenPlay*` libraries and apps,
`Apps\ScriptEditorDemo`, `Perforce`.

### 2.2 Describing a class in hand-written C++

The `GD_*` macros in `Description\GDMacros.h` register classes into `GDClassRegistry` at static initialisation.
**No generated code is needed**; the test fixture (`Tests\Fixture\Classes`) is written this way.

```cpp
GD_ENUM(Faction, Neutral, Goblin, Guard)
GD_ENUM_FLAGS(Element, Fire, Ice, Poison)

class Level : public GDItem
{
    GD_CLASS(Level, GDItem)
    GD_ENUM_IN_CLASS(Level, Weather, Clear, Rain, Storm)
    GD_PROPERTY(Weather, Sky, Weather::Clear)
    GD_ALLOWED_CHILDREN(Enemy, Loot)
public:
    Level();
    ~Level() override;
};

// excerpts from the fixture class Loot
GD_PROPERTY(double, Volume, 0.5)
GD_ATTR_WIDGET(Volume, "Slider,Min=0,Max=1,Step=0.05,Decimals=2")
GD_ATTR_GROUP(Volume, "Numbers")
GD_ATTR_TOOLTIP(Volume, "0 to 1")
GD_PROPERTY_LIST(std::string, Tags)
GD_PROPERTY_DICTIONARY(std::string, std::int32_t, Scores)
GD_ASSET(Sprite)
GD_REFERENCE(Enemy, Dropper)
GD_REFERENCE_LIST(Enemy, Carriers)
GD_REQUIRED_COMPONENT(Transform2D, Transform)
GD_OWNED(Trinket, Prize)
GD_OWNED_LIST(Trinket, Trinkets)
GD_IS_LEAF
```

- Classes: `GD_CLASS_ROOT`, `GD_CLASS`, `GD_CLASS_KIND`, `GD_CLASS_ABSTRACT`, `GD_STRUCT` (+ `GD_COMPACT`).
- Property attributes: `GD_ATTR_{WIDGET,GROUP,TOOLTIP,READONLY,HIDDEN,DO_NOT_SERIALIZE,SHOW_AS_CHILDREN,DEPRECATED_NAME,COMMENT,EXTRA}`.
- Class attributes: `GD_CLASS_{DISPLAY_NAME,ICON,COLOR,GROUP,COMMENT,EXTRA,READ_ONLY}`, `GD_IS_LEAF`, `GD_OWN_FILE`,
  `GD_NAME_{FROM,UNIQUE,READ_ONLY}`, `GD_ASSOCIATED_EXTENSIONS`, `GD_SERIALIZE_CHILDREN_INLINE`,
  `GD_CHILD_SORT_ALPHABETIC`, `GD_ALLOWED_CHILDREN`.
- Value types: bool, all integer widths, float, double, `Fixed`, `std::string`, `Color`, `DateTime`, `UniqueId`,
  `Vector2/3/4`, enums, flags, structs, lists, dictionaries.
- Widget hints (`DDWidgetTable.cpp`): Slider, Range, File, Folder, Hex, Font, ComboBox, List, Pointer, Multiline.
- Rules: one attribute macro per line (they use `__LINE__`, which also gives property order); no top-level comma in
  type arguments; base class name unqualified; class names are global strings; enum values are sequential (or flags)
  with no per-value display names; a new widget name needs a `DDWidgetTable` entry as well as a
  `GDEWidgetFactory::Register` call; MSVC needs `/Zc:preprocessor`.
- Class libraries must be linked with `$<LINK_LIBRARY:WHOLE_ARCHIVE,...>` (or compiled into the exe) or the static
  registrations are dropped. Call `GDClassRegistry::Instance().AddApplication(name, version, breaking)` before first
  use of `GDDescription::Instance()` to stamp files with the application name and version.

### 2.3 Model

- Tree: `GDObject` (id, Name, Comments, components) -> `GDItem` (ordered children) -> `GDProject` (root);
  `GDComponent`. Creation through `GDRegistry`; `GDCreateCompleters` fills in owned parts of new items.
- References: `ObjectRef`, `GDReferenceIndex`, `GDFixupTable`; delete clears referrers and undo restores them.
- Undo/redo: `GDCommandStack` (one linear stack, save markers, merge window), `GDTransaction`, `GDCompoundCommand`.
- Dirty tracking by value (`GDDirtyTracker`) and per file (`GDProjectFiles`, `GDTouchedFiles`).
- Files: JSON, envelope `$format:"GD.Data"`, `$formatVersion`, `$app`, `$descriptionVersion`, `$breakingVersion`,
  `$root`; records have `$type`, `$id`, `$name`, `$order`, `$children`, `$components`. Unknown keys preserved,
  deprecated names migrate, writes are atomic. Default one `*.gddata.json`; a class with
  `GD_OWN_FILE("Scenes/{Parent.Name}/{Name}.x.json")` gets its own file. `GDLoader::LoadProject` scans the project
  folder recursively and loads everything at once (no lazy loading).
- Copy/paste, multi-select common-property editing, name search in tree and table. No user-data validation
  framework, no property search. One open project at a time.

### 2.4 UI

- Retained widget tree (`GDEWidget`), own `Signal<>`, box and grid layouts, event loop in `GDEApplication`, several
  OS windows. Widgets emit a `GDEDrawList` drawn by `GDESdlRenderBackend` with `SDL_Renderer`; the recorded draw
  list makes text-based UI tests possible. Text is SDL3_ttf (FreeType + HarfBuzz). DPI aware.
- Controls: label, button, checkbox, text field, multi-line text area, spin box, slider, dropdown, popup list,
  search field, colour field, progress bar, status bar, tooltip, frameless title bar.
- Containers: scroll area, splitter, tab bar, collapsible group, full docking (tabs, splits, floating, saved layouts).
- Data views: tree (multi-select, internal drag and drop, rename), list, table (sort, resize, cell editors),
  grid/thumbnail view.
- Other: menu bar, context menus, dialogs, native file/folder dialogs, command registry, keymaps, JSON themes
  (`GDDark`, `GDLight`), SVG icon packs, Markdown viewer, node graph view (`Ui\Graph`), clipboard, audio player.
- Editor layer: project tree, property panel, table, history, output/log and assets panels, options dialog, colour
  picker and image preview dialogs. Extension points: `AddPanel`, `AddDynamicPanel`, `ReplacePanelContent`,
  `Menus()/AddMenu`, `AddOptionsPage`, `GDEWidgetFactory::Register`, `GDCreateCompleters`, `GDEProjectTreeDecorator`.
- Jobs: `GDEJob` / `GDEJobRunner` run cooperative time-sliced jobs on the main thread, **one at a time**, with
  progress and cancel; a job may return `Waiting` while a worker thread it owns does the work
  (`GDEPerforceRefresher` is the pattern). No thread pool and no documented thread-safe post-to-main-thread.
- Images: `GDEImageLoader` reads SVG, PNG, BMP, JPEG, GIF (first frame), TGA; no WebP. `DrawImage` takes **file
  paths only**; no public way to draw an in-memory bitmap; decoding is synchronous. No compositing, resize or PNG
  writing.
- **Gaps RetroManager must fill**: in-memory image drawing, asynchronous thumbnail decoding, image
  compositing/resize/encode, OS file drag and drop, a canvas/scene editor (for mixes), a general worker/parallel
  job facility, toolbar.

### 2.5 Third party and assets

All vendored under `Libraries\Cpp\ThirdParty` (see its `README.md`):

| Library | Version | Licence |
|---|---|---|
| SDL3 (32 MB) | 3.4.18 | zlib |
| SDL3_ttf (18 MB with FreeType 2.13.2 and HarfBuzz 8.5.0) | 3.2.2 | zlib; FreeType is **FTL**; HarfBuzz "Old MIT" |
| yyjson 0.13.0, doctest 2.5.3, lunasvg 3.5.0, md4c 0.5.2 | | MIT |
| plutovg 1.3.1 | | MIT; includes FreeType-derived files under **FTL** and stb headers |

Assets (`Tools\Assets`): fonts Inter 4.1 and JetBrains Mono 2.304 (**SIL OFL 1.1**), CourierPrime (ScreenPlay
only; drop); Material Symbols icons (Apache-2.0); themes; keymaps. Drop `Help\ScreenPlay`, `ScreenPlay\`,
`PerforceFileTypes.json`.

### 2.6 Coupling to cut

- **Perforce**: `GDProjectFiles` (Model); `GDSerializer`, `GDProjectSaver`, `GDProjectVersionControl`
  (Serialization); `GDEEditorOptions`, `GDEDocumentManager`, `GDEPerforceRefresher`, `GDEEditorApplication`,
  `GDEDrawListCheck` (Editor). A null `GDPerforce*` is accepted everywhere, but `GDProjectSaver::DoDelete` with
  null **leaves the file on disk**, so a removed own-file item would reload. This must become a real delete.
- **Descriptions**: `GDArtefact.cpp`, `GDDynamicObject.*`, `GDEDescriptionLoader`, the `--description` /
  `--no-fixture` options, and `GDEDocumentManager`'s scan for `*.gddesc.json`. Tests use `Fixture.gddesc.json`
  and expected UI recordings include its classes, so cutting it means reworking the fixture and expected files.
- **App assembly**: the editor `Main.cpp` links `GDTestFixture` and `ScreenPlayData` and hardcodes fixture item
  names. `FindAssetsRoot()` lives in each app's main; it belongs in the library.
- **Branding**: `GDEApplicationOptions::organisation = "IdolMinds"` (settings folder), user agent
  `"GenericDataTools/1.0"`, comments citing internal documents and ScreenPlay. No copyright headers in the sources.
- `Docs\ClaudeReference` in TableTop holds notes on unrelated projects; **do not copy it**. Candidates to bring
  over after review: `Docs\ClaudeReference\Seed\GenericDataFramework.md` (architecture guide, 1,511 lines) and
  `Seed\DataFileFormats.md`.

### 2.7 Build, tests, conventions

- Windows x64, MSVC (`cl`), Ninja, CMake >= 3.28, **C++23**, `/W4 /WX /permissive- /utf-8`. Presets
  `Win64-Debug`, `Win64-Release`. `Build\Build.ps1 -Preset <p> [-Test] [-Clean] [-Target x]`.
- doctest, one exe per module (about 1,900 test cases without Perforce). UI tests run on SDL's dummy drivers and
  compare text draw lists with `Expected/` files. `HeadlessCheck.ps1`: gate 1 load / round-trip / replay a command
  log / undo-redo; gate 2 the editor's `--draw-list-check`.
- Conventions (TableTop `CLAUDE.md`, "C++ tool conventions"): PascalCase files; one class per file; PascalCase
  types and functions; `m_` / `s_` members; no free helper functions; no lambdas or `std::function` as callbacks
  (`Signal` with member slots); `std::expected` for errors; `unique_ptr` ownership; UTF-8 `std::string`; model and
  UI on the main thread; widgets paint only theme tokens.
- Effectively Windows only today (Net is WinHTTP + Credential Manager; a few MSVC-only calls).

### 2.8 Net library

`GDHttpClient::Send(request, cancel)` -> `std::expected<GDHttpResponse, Error>`; synchronous, callable from any
thread. Limits: HTTPS only, redirects not followed, body only in memory (no download to file, no progress), no
decompression, new connection per request, no retry or throttling. `GDSecretStore` / `GDWindowsSecretStore`:
get / set / remove in Windows Credential Manager. Fakes exist for both.

## 3. BatoceraManager

App = `Src\Apps\BatoceraManager`, Lib = `Src\ToolLibs\BatoceraUtilsLib` in RetroTools.

### 3.1 Data model (`App\Model\BatoceraData.h`)

Project file `.batoceraproj`: JSON from the old framework (`$type`, `GDEName`, `Children`; booleans as
`"true"`/`"false"` strings; enums by name; references as the target's UniqueId).

- **`BatoceraProject`**: `ProjectName`, `PixelcadeMarqueesSourcePath`, `UsesHighResMarquees` (true),
  `CreatedMarqueesSourcePath`, `LaunchBoxDataPath`. Children: one `BatoceraConfig`, then `BatoceraSystem`s.
- **`BatoceraConfig`**: no properties; child order of the refs is their priority. Children:
  - `BatoceraFilesRef` (base): `UseInImport` (true), `UseForShare`, `UseForRoms`, `UseForMetaData`,
    `MediaSearchPattern` (e.g. `media/{Tag}/{GameName}.*`), `MetaDataMode` (`kInclude` / `kExclude`).
    Children `MetaDataMapEntry` (`SrcTag`, `DstTag`).
  - `BatoceraImageRef` adds `UseForBoot`, `Filename` (`.img`). `BatoceraShareRef` adds `ShareFolder`.
  - `BatoceraPlatform`: `Platform` (`RetroEnums::PlatformEnum`).
- **`BatoceraSystem`** (name = roms folder id): `IsIncluded`, `MaxGamesToKeep` (0 = no limit), `PixelcadeID`,
  `PixelcadeMarqueePath`. Child order is persisted (alphabetical or by ranking).
- **`BatoceraGame`**:
  - Selection: `IsIncluded`, `MakeFavorite`, `MakeKidGame`, `PixelcadeMarqueePath`, `GeneratedMarqueePath`,
    `OurRanking` (-1), `RomPath` (`./x.zip`).
  - Metadata: `Name`, `Description`, `Rating`, `ReleaseDate`, `Developer`, `Publisher`, `Genre`, `GenreId`,
    `Players`, `Language`, `Region`, `PlayMode`, `Family`, `ArcadeSystemName`, `SortName`, `Tags`,
    `ScreenScraperId`, `GameId`.
  - Hashes: `Crc32`, `Md5`, `CheevosHash`, `CheevosId`, `ContentHash` (never populated).
  - Device state: `IsFavorite`, `IsHidden`, `IsKidGame`, `PlayCount`, `LastPlayed`, `GameTime`, `MultiDisk`.
  - Media paths: `ImagePath`, `ThumbnailPath`, `MarqueePath`, `FanartPath`, `BoxbackPath`, `BezelPath`, `MapPath`,
    `MixPath`, `TitleshotPath`, `WheelPath`, `MagazinePath`, `CartridgePath`, `BoxartPath`, `VideoPath`,
    `ManualPath`, `CustomMediaPaths` (tag -> path).
  - 16 references to the `BatoceraFilesRef` each item came from (`SourceImageForRom` and one per media field).

### 3.2 Features

Most are implemented inside the window class `BatoceraManagerWindow` (`App\BatoceraManager.cpp`).

- **Sources**: `.img` files or share folders (`<root>/roms/<sys>` or `<root>/<sys>`). A `gamelist.xml` is
  required; there is no raw ROM folder scan.
- **Import Data**: refs in tree order; skips entries with empty `<desc>` (treated as BIOS) and `ar_sprg.zip`;
  matches existing games by ROM path, ScreenScraperId, GameId, CheevosHash, then simplified name; first ref wins.
  Media resolution walks metadata refs, first hit per destination tag wins. Also: Update Metadata, Import New
  Games, Prune Missing Games, Import Game IDs Only.
- **Filter By List File**: user `.txt`, one title per line, `#` comments, `:` separates aliases, line order is
  rank. Matches by LaunchBox id (`LaunchBoxNameIndex`, `LaunchBoxPlatformMap`) or `GameTitleMatcher::Score`
  (threshold 0.72), greedy best-score assignment; honours `MaxGamesToKeep`; sets `OurRanking`. Not undoable.
- **Delete Low Ranked**: excludes `Rating < 0.4` unless developer/publisher is one of a fixed list.
- Exclude/Include All, order alphabetically / by ranking, Update Counts, Hide Excluded, Clear/Copy Favorites and
  Kid Games, tree decorations (`BatoceraTreeCustomizer`).
- **Names**: `Lib\GameNames\GameTitleMatcher` (normalisation, sequel gates, scores). No parent/clone or region
  dedupe. `LaunchBoxNameIndex` parses LaunchBox `Metadata.xml` / `Files.xml` with a binary cache.
- **Marquees**: Gather Pixelcade Marquees (fuzzy match by `PixelcadeID`); Generate Marquee (source marquee or
  wheel over fanart/image/solid colour, 1920x360 PNG). `BatoceraMarqueeUtils`.
- **Export** (`BatoceraRomsExporter`, `BatoceraBiosExporter`, `BatoceraExportDataWorker`, `GamelistWriter`,
  `Lib\FileUtils\BatoceraWriteDest`):
  - Layout: `<root>/roms/<sys>/<rompath>`, `.../media/<tag>/<romBase>.<ext>`, `.../videos/`, `.../manuals/`,
    `.../gamelist.xml`, system-root `*.txt`, `<root>/bios/...`; empty folders and gamelists for the other systems.
  - ROM collection (`BatoceraGame::CollectRomArtifacts`): daphne folder + zip; `.scummvm` parent folder; `.m3u`
    plus referenced discs; default file plus same-named sibling folder.
  - `gamelist.xml` is **regenerated from the project, never merged** (so device play state is overwritten).
  - Export Data: confirms, **deletes the contents of `<root>/roms`**, writes everything.
  - Export New Data: skips a file when the destination has the **same byte size**; then **deletes every file
    under `/roms` not written this run**.
  - Export Meta Data Only; Export Gamelists.
- **BIOS**: console BIOS from `batocera_system_bios.tsv`; arcade follows the `romof` chain from `mame_deps.tsv`
  (mame -> `bios/mame`, fbneo/neogeo -> `bios/fbneo`). Data files in `Apps\BatoceraManager\Data`, generated by
  `Scripts\GenerateBatoceraBiosData.py` and `Scripts\GenerateMameDeps.py`.
- **Image reading** (own code, no third-party library): `Lib\Gpt\GptTable`, `Lib\Ext4\Ext4Reader` (extents
  required; symlinks not followed), `Lib\FileModel` (`MemFileTree`, `ContentSource`), `Lib\BatoceraDiskImage`,
  `Lib\FileUtils\BatoceraFileSource` (one interface over images and folders). Browser:
  `App\Views\BatoceraImageBrowser`, `DIInfoView`, `DriveBar`; search, image preview, Export File / Directory.
- **Image creation and etching (dropped)**: `BatoceraImageWriter`, `BatoceraImageBuilder`, `Ext4Writer`,
  `GptTable::writeToSink`, `BatoceraEtcher`, `EtcherUtils`, `EtchDialog`, `EtchConfirmPage`, `DrivePartitionView`.
- **Hashing**: `RomHasher::ComputeContentMd5` exists but its only caller is disabled; hashes come from gamelists.
- **Gamelist library** (`Lib\GameLists`): `GameListReader`; `GameListWriter` merges by `<path>` (used by
  RetroScraper, not by BatoceraManager).

### 3.3 Platform assumptions

Only Batocera is modelled: `/userdata`, `/roms`, `/bios`, folder names equal platform enum names, EmulationStation
gamelist format, GPT with FAT32 BOOT and ext4 SHARE. No Knulli, RetroBat or Recalbox behaviour exists anywhere.

### 3.4 Known problems worth not copying

Export New Data compares by size only and prunes everything else under `roms`; export overwrites device play
state; `SortName` is lost on export; ROM copy failures are ignored; cancel is checked only between systems;
`Ext4Reader` group-descriptor offset is probably wrong for 1 KB blocks; two LaunchBox parsers and two fuzzy
matchers exist; much logic sits in the window class.

### 3.5 Old project files as found (2026-12-21)

Nine `.batoceraproj` files of the user's (the largest 45 MB, 17,034 games; 77,254 games and 159 system objects
in total, 38 distinct systems, all of them ids in `Systems.json`) were read, without changing them, to check the
new data classes against real data. For the import of old projects (plan stage 10):

- **Keys.** The item name is `GDEName` (there is no `objectName`). Every object also has housekeeping keys that
  are ignored: `UniqueId`, `ChildOrderVal`, `CreatedBy`, `CreationDate`, `LastModifiedBy`, `LastModifiedDate`,
  `CurrentFilename`. File order is child order. Defaults are omitted in older files (`UseInImport` = true,
  `MetaDataMode` = include, `MaxGamesToKeep` = 0).
- **Ids and references.** `UniqueId` is written as hex (`0x...`) in most files and as decimal in two; reference
  values are always decimal. Parsed both ways, every one of about 480,000 references resolves to a source in the
  same file.
- **Every old property has a home** in the new classes or is dropped on purpose by the plan. One property not in
  the survey: `TargetRomsPath` on the project (two small old files), not carried.
- **Game names.** The gamelist name is the `Name` property; `GDEName` is a tree label made unique (33 games
  differ, such as multi-part tape games). The importer sets the item name from `Name`. The same `Name` occurs
  twice in a system about 15 times, which `RetroGame` allows; such games share a scrape-cache key. Names contain
  `:` (10,174), `/` (280), `?`, `*`, `"` and `|`, and six have leading or trailing spaces: item names must
  accept these, and nothing may build a file name or a tree path from a game name without escaping.
- **Systems.** Three files hold a second `c64` system object nested inside another system (a leftover); the
  importer flattens and merges. Systems and `BatoceraPlatform` objects are not one to one: systems are created
  from the system objects only.
- **BIOS source.** The new `UseForBios` has no old counterpart; set it from `UseForShare` (the share donor)
  before that flag is dropped.
- **Values to normalise.** `ReleaseDate`: 73% `yyyyMMddThhmmss`, 26% `dd/MM/yyyy`, a few year-only or `199?`.
  11,846 image paths lack the leading `./`. `LastPlayed` is always `yyyyMMddThhmmss`; `RomPath` always starts
  with `./`. `CustomMediaPaths` only ever holds the key `controlpanel`. `Rating` is 0..1; all counters fit 32
  bits; the longest description is about 19,500 characters.
- **Paths.** Sources are absolute Windows paths on other drives; the importer must not require them to exist.
  Two share entries per project are old scraper output folders (not used for import or ROMs), which in the new
  model are closer to scraper or destination settings than to sources: decide at import.
- **Sizes.** 3% to 30% of a project's games are included. The largest system is `mame` with 2,929 games.
  Several of the files are copies of one lineage and share most of their games.

## 4. RetroScraper

App = `Src\Apps\RetroScraper` in RetroTools.

### 4.1 Data model

Project file `.scraperproj` (same JSON framework). `RetroScraperProject`: `ImageCacheRoot` (the cache folder,
shared across projects), `ReferenceGameLocationRoot` (roms folder whose gamelists give the games),
`OutputGameLocationRoot`. Children `RetroScraperConfig`, `ScrapedData`, `MixData`.

**Config** (`Model\Config\ConfigData.h`):

| Class | Properties | Children |
|---|---|---|
| `RetroScraperConfig` | `RegionPriority` list of `RegionEnum`; `DefaultSource` (`ImageSource`, kAny); `ScreenScraperCacheRefreshDays` (7) | `RetroScraperSystemConfig` |
| `RetroScraperSystemConfig` | `SpecificSystems` list of platform (empty = all); `Category` (unimplemented) | `RetroScraperGameConfig`, `RetroScraperSystemMediaConfig`. All matching configs apply |
| `RetroScraperGameConfig` | - | `RetroScraperGameMediaConfig`, `ShaderProcessedGameImageConfig`, `RetroScraperGameMixConfig` |
| `MediaFallback` (base) | `Source`; `RegionOverride`; `PreferredDimensions`; `DimensionTolerance` (1.5); `DimensionMatchMode` {kDensity, kAspectRatio, kPreferSmallest} | |
| `GameMediaFallback` | + `MediaType` (`GameImageMediaType`, kBoxFront) | |
| `SystemMediaFallback` | + `MediaType` (`SystemImageMediaType`, kSystemLogo) | |
| `StaticFileFallback` | + `MediaFile` | |
| `RetroScraperSystemMediaConfig` | as `SystemMediaFallback` | `SystemMediaFallback`, `StaticFileFallback` (ordered) |
| `RetroScraperGameMediaConfig` | as `GameMediaFallback` + `OutputTag` (gamelist tag and folder; empty = not published), `Priority` {kLow, kMedium, kHigh} | `GameMediaFallback`, `SystemMediaFallback`, `StaticFileFallback` |
| `ShaderProcessedGameImageConfig` | `SdlShader`, `Arguments`, `ImageScale`, `ScaledSize` | media config and fallbacks |
| `RetroScraperGameMixConfig` | `OutputTag`; `Mix` reference to a `MixImage` | |

**Scraped** (`Model\Scraped`): `ScrapedData` -> `RetroScraperSystem` (`System`) -> `RetroScraperGame` (`RomPath`,
`GameName`, `Crc32`, `Md5`, `ScreenScraperGameId`, hidden `ProcessedImageTags`) -> `RetroScraperGameMedia`
(`SourceUrl`, `Crc`, `Region`, `StorageLocation`, `FileSize`, `Source`, `ConfigRef`, `Locked`, `MediaType`,
`HasAlternatives`); and `RetroScraperSystemMedia` under the system.

**Mix** (`Model\Mix\MixData.h`):

| Class | Properties | Children |
|---|---|---|
| `MixData` | - | `MixImage`, `RetroScraperStaticImageConfig`, `MixMediaSources` |
| `MixMediaSources` | - | `MixGameMediaSource`, `MixSystemMediaSource` |
| `MixGameMediaSource` / `MixSystemMediaSource` | as the game / system media source configs | fallbacks |
| `RetroScraperStaticImageConfig` | `ImagePath` | |
| `MixImage` | `CanvasPixelSize` (1024 x 1024) | `MixLayer`, `MixImageFallback` |
| `MixImageFallback` | as `MixImage` | `MixLayer` |
| `MixLayer` | `MediaConfig` reference; `TextureFilter` {kBilinear, kNearest}; components `GDETransformComponent` (`Pos`, `Anchor`, `Origin`, `Rotation`, `Scale`, `SizeMode` {kNatural, kFitWithin, kStretch}, `FitSize`) and `GDEDisplayComponent` (`Visible`, `Opacity`, `ZIndex`) | nested `MixLayer`, image operations, embedded media sources |

Image operations (`GDEDataEditorLib\ImageOps`): `GDEImageClip`, `GDEImageResize`, `GDEImageTransform`; app-side
`ShaderEffectImageOp`. Layout: `topLeft = Anchor*parent + Pos - Origin*box`
(`GDEPlacedGraphicsItem::ComputePlacedLayout`). Compositing is CPU (`Scrapers\MixCompositor.cpp`): primary
`MixImage` if all visible layers resolve, else the first fully resolved fallback; stable sort by `ZIndex`.

### 4.2 The scrape cache (must stay compatible)

Location: the project's `ImageCacheRoot`.

```
{ImageCacheRoot}/
  MediaCache.dat
  ScreenScraperCache/{system}.dat
  LaunchBox/  Metadata.zip, Metadata.xml, Mame.xml, Files.xml, lbindex.dat
  {system}/{FsSafe(gameName)}/{Type}.{ext}, {Type}_0001.{ext} ... _9999, then {Type}_overflow.{ext}
  {system}/_System/{SystemType}.{ext}
```

- `{system}` = platform enum name without `k`, lowercased (`kNes` -> `nes`). `{Type}` = media type enum name
  without `k` (`BoxFront`). `ext` = ScreenScraper `format` lowercased, else the URL suffix, else `png`.
- `FsSafe`: replace each of `\ / : * ? " < > |` with `_`, strip trailing `.` and space, empty -> `_`.
- `storageLocation` is relative to `{root}/{system}/`.

**Encoding** of the three binary files: Qt `QDataStream` version `Qt_6_0`, big-endian. bool = 1 byte; int32 /
uint32 = 4; uint64 = 8; `QString` = uint32 **byte** length then UTF-16BE (null string = `0xFFFFFFFF`); list / hash
= uint32 count then elements (hash: key then value); `QDateTime` = int64 Julian day, uint32 ms since midnight,
uint8 time spec (0 local, 1 UTC, 2 offset + int32). *These primitive encodings were stated from knowledge of Qt,
not read from the repository. A look at the headers and first records of a real cache on 2026-12-21 (`MediaCache.dat`:
'RMCX', version 4, 40,501 records; a `ScreenScraperCache` file: 'RSSC', version 4) agreed with them for integers,
strings and the null string; `QDateTime` and the later record fields are still to be verified by reading whole
files (plan, stage 6).*

**`MediaCache.dat`** (`Model\Cache\MediaCacheStore.cpp`): header u32 magic `0x524D4358` ('RMCX'), u32 version
**4**, u32 count. Record:

```
i32 platform; QString gameName; i32 mediaType; i32 source;
QString sourceUrl, crc, md5, sha1, region, storageLocation;
u64 fileSize; i32 imageWidth; i32 imageHeight;
bool anyPreferred;                                  // ignored at v>=4
bool isSystemMedia; i32 systemMediaType;            // v>=2
bool isPeekedOnly;                                  // v>=3
u32 n, n x i32 preferredForTypes; u32 m, m x i32 preferredForSystemTypes;   // v>=4
```

Keyed by (platform, exact game **display name**), with lookups by URL or CRC. System records have an empty
`gameName`. `isPeekedOnly` = a candidate whose size is known but which was never downloaded. `sourceUrl` is empty
for ScreenScraper (CRC is its identity); LaunchBox uses `https://images.launchbox-app.com/{file}`. Reads v1-4.
Hazard: an unknown magic or version loads as empty and a later save would overwrite the file.

**`ScreenScraperCache/{system}.dat`** (`ScreenScraperCacheStore.cpp`): header u32 `0x52535343` ('RSSC'), u32
version **4**, u32 game count. Game: `QString gameName, gameId, systemeId; QDateTime lastFetched; bool found;
u32 mediaCount;` then per media `QString type, parent, region, support, crc, md5, sha1, format; u64 fileSize`.
Negative results (`found = false`) are stored only on a definitive not-found. Media URLs are never stored (they
carry credentials); they are rebuilt.

**`LaunchBox/lbindex.dat`** (`Scrapers\LaunchBoxMetadataIndex.cpp`): magic `0x4C424958` ('LBIX'), version **7**;
hash `"LBPlatform|normalizedName"` -> DatabaseID; hash lowercase romname -> id; i32 group count; per group i32
dbId, i32 record count, then per record `QString type, region, fileName, crc`. Rebuilt from `Metadata.xml` on a
version mismatch, so it need not be byte-compatible.

**Enum integers stored in the cache** (append-only; never renumber):

- `PlatformEnum` (`Lib\RetroEnums.h`) and the ScreenScraper system id: 0 Unknown; 1 3ds 17; 2 Atari2600 26;
  3 Atari5200 40; 4 Atari7800 41; 5 C64 66; 6 Daphne 49; 7 Dreamcast 23; 8 Jaguar 27; 9 Mame 75; 10 Megadrive 1;
  11 Model2 54; 12 Model3 55; 13 Naomi 56; 14 Naomi2 230; 15 Neogeo 142; 16 Neogeocd 70; 17 Nes 3; 18 Ps2 58;
  19 Psx 57; 20 Saturn 22; 21 Snes 4; 22 Switch 225; 23 Gba 12; 24 3do 29; 25 Amiga1200 64; 26 AtariSt 42;
  27 Colecovision 48; 28 Fbneo 75; 29 GameCube 13; 30 Intellivision 115; 31 N64 14; 32 Scummvm 123; 33 Amiga500 64;
  34 AmigaCd32 130; 35 Apple2 86; 36 Apple2Gs 217; 37 Atari800 43; 38 C128 66; 39 MasterSystem 2.
- `GameImageMediaType` from 0: Screenshot, TitleScreen, GameSelectScreen, GameOverScreen, HighScoreScreen,
  BoxFront (5), BoxBack, BoxSpine, Box3D, BoxTexture, CartFront (10), CartBack, Cart3D, Disc, Disc3D,
  MediaTexture (15), ClearLogo, LogoHD, WheelCarbon, WheelSteel, SteamGrid (20), Marquee, ScreenMarquee,
  ScreenMarqueeSmall, FanartBackground, FanartBoxFront (25), FanartBoxBack, FanartCartFront, FanartCartBack,
  FanartDisc, FlyerFront (30), FlyerBack, ArcadeCabinet, ArcadeControlPanel, ArcadeControlsInfo,
  ArcadeCircuitBoard (35), MixV1, MixV2, Bezel16x9, Bezel4x3, Map (40), Banner, Square, Poster, Icon (44).
- `SystemImageMediaType` from 0: SystemLogo, SystemLogoSvg, SystemLogoMonochromeSvg, SystemWheel, SystemPhoto,
  SystemController, SystemIllustration, System3DRender, SystemBackground, SystemBanner, SystemMarquee,
  SystemDefaultBox, SystemDefaultCart, SystemDefault3DBox, SystemDefault3DCart.
- Media `Source`: 0 Unknown, 1 ScreenScraper, 2 LaunchBox, 3 Local. `RegionEnum`: 0 Any, World, NorthAmerica,
  Europe, Japan.

### 4.3 Scraping

- Sources: ScreenScraper (`https://api.screenscraper.fr/api2/`: `ssuserInfos.php`, `jeuInfos.php`,
  `systemesListe.php`, `mediaJeu.php`, `mediaSysteme.php`) and the LaunchBox Games DB (offline
  `Metadata.zip`, ~475 MB, unpacked with external `tar`).
- Identification: `gameid` if known, else system id + md5 + crc + file name + size. **Hashes come from
  gamelist.xml; ROMs are never hashed.** LaunchBox by normalised name (MAME / FBNeo by ROM base name first).
- Credentials: developer id from a git-ignored local header (ScreenScraper disabled if absent); user login in
  Windows Credential Manager (target `RetroTools_ScreenScraper_User`).
- Media type strings: `Scrapers\ScreenScraper\ScreenScraperSystemMap`; LaunchBox types in `LaunchBoxTypesFor`.
  Region order: configured, then `wor, us, eu, jp`, then any.
- Flow (`ScraperManager` on the UI thread owns model and cache; `ScraperWorker` on a thread does the network):
  build requests per fallback level; with preferred dimensions gather all candidates, peek partial downloads
  (<= 256 KB) for the size, rank (`RankDimensionCandidates`), download the winner, record losers as peeked-only;
  otherwise try sources in order with URL/CRC cache hits skipping the download; upsert cache and model; `Locked`
  nodes are never touched; up to 5 retry passes; writes `ScrapeReport.txt`.
- Limits: LaunchBox concurrency 1; ScreenScraper uses the account's `maxthreads`; `requestspermin` is parsed but
  not enforced. Errors classified in `SSError` (quota 430 disables ScreenScraper for the run). Images validated by
  magic bytes. Timeouts 90 s metadata, 30 s download inactivity.

### 4.4 Generated images and publishing

- Shaders: `GDEImageProcessingLib\ShaderProcessor` uses **librashader** (MPL-2.0 / GPL-3.0) on OpenGL 3.3 with
  `.slang` / `.slangp` presets. No video or ffmpeg code exists.
- `ProcessedImageGenerator` writes PNG to `{Output}/{system}/media/{OutputTag}/{romStem}.png`; staleness tags are
  SHA1 values stored in `ProcessedImageTags` (a port that does not reproduce them regenerates each image once).
- Publish (`Scrapers\MediaPublisher.cpp`): regenerate stale images; copy each slot to
  `{Output}/{system}/media/{tag}/{romStem}.{ext}`; merge `gamelist.xml` (`<path>`, `<name>`, media tags). "New
  only" skips when size matches and the destination is newer. System media is not published.
- Import ("Update From Game Lists"): syncs systems and games from the reference root by ROM path; skips games with
  an empty `<desc>` or marked hidden.

### 4.5 Commands and views

Scrape; Scrape Game / System Images; Update From Game Lists; Remove Duplicate Entries; Re-evaluate Best Matches;
Update ScreenScraper Cache; ScreenScraper Account; Repair Cross-Game Storage Locations; Verify Media Cache;
Publish / Publish New; Regenerate Stale Images; Bulk Classify.

Views (`App\Views`): `GameView` (per-slot image cells, mix previews, thumbnail size, add local media),
`GameMediaCellWidget`, `AlternativesController`, `GameAlternativesDialog`, `BulkClassifyDialog`,
`AddLocalMediaDialog`, `MixEditorView` (WYSIWYG layer placement), `ScrapeView` (live progress),
`RetroScraperTreeCustomizer` (missing-media badges).

### 4.6 Known problems worth not copying

Cache keyed by display name (renames orphan media; same-named ROMs share records); no cache locking; unreadable
`MediaCache.dat` can be overwritten; `lbindex.dat` never refreshes; output collisions for the same ROM stem in
different subfolders; `GameListWriter` replaces an unparseable gamelist and writes non-atomically; import drops
games with no description; no request-per-minute throttle.

## 5. How the two old applications relate

Neither reads the other's project. They share `BatoceraUtilsLib` (gamelist IO, `RetroEnums`, media tag names) and
an on-disk hand-off: RetroScraper publishes `media/<tag>/<rom>.<ext>` plus a merged `gamelist.xml` into an output
folder, and BatoceraManager consumes that folder as a metadata source. BatoceraManager also reads LaunchBox
`Metadata.xml` from the scraper cache folder. This hand-off, and the duplicated game lists on each side, is the
"back and forth" that RetroManager removes.

Media layout (`Docs\RetroToolsMediaLocations.md` in RetroTools): `<roms>/<system>/media/<tag>/<game>.<ext>`, tag =
gamelist tag = folder name; 15 standard EmulationStation tags plus free-form custom tags; `marquee` is the
1920x360 second-screen strip, `wheel` the carousel logo, `mix` the composite.
