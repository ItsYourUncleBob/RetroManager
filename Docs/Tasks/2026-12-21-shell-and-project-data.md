# Stage 2 - RetroManager shell and project data

Started 2026-12-21. Stage 2 of `Docs/PlanningDocs/RetroManagerPlan.md` (section 8); the data model is section 5,
the system table section 6, and the old classes are described in `Docs/PlanningDocs/SourceSurvey.md` (3.1, 4.1,
4.2).

## Goal

`RetroManager.exe` opens, and the whole project tree of plan section 5 can be created, edited, saved and loaded:
a project with systems, hand-made games, a full scraper configuration, a mix and destinations is built in the UI,
saved, reopened identical, with undo / redo across all of it. No importing, scraping or exporting yet.

## Plan

### Step 1 - Library support (in GenericDataEditor)

Tracked in `../GenericDataEditor/Docs/Tasks/2026-12-21-application-support.md`: the library usable as a CMake
subdirectory, application asset folders, application-registered property widgets.

### Step 2 - Build and shell

- `CMakeLists.txt`, `CMakePresets.json` (`Win64-Debug`, `Win64-Release`, as the library), `Tools/Build.ps1`.
  The library is found at `../GenericDataEditor` by default; the cache variable `GENERIC_DATA_EDITOR_ROOT`
  overrides it. No absolute path in any tracked file. SDL3 / SDL3_ttf come from the library's `External/`
  (fetched with its `Tools/FetchDependencies.ps1`); a clear message when they are missing.
- Targets: `RetroManagerCore` (static library, UI-free: everything in `App/Src` except `RetroManager/` and
  `Views/`), `RetroManager` (the program), `RetroManagerTests` (doctest, `App/Tests`).
- `App/Src/RetroManager/Main.cpp` on `GDEEditorLauncher`: application name `RetroManager`, title "Retro Manager",
  root class `RetroProject`, settings under the application name (no organisation), application asset folder
  `App/Assets` on top of the library's, application / window icon. Same conventions as the library's `CLAUDE.md`
  (C++23, `/W4 /WX`, PascalCase files, one class per file, no lambdas as callbacks, `std::expected`).
- `.gitignore`: `/Build/`.
- ctest: a headless start (`--headless 3`) on a small made-up project in `App/Tests/Data`.

### Step 3 - Project data classes (`App/Src/Data/{Games,Scraper,Mix,Destinations}`)

All classes of plan 5.1 with the property changes of 5.2 - 5.4, written with the `GD_*` macros:

- groups, tooltips and widgets for every property; class display names and icons; allowed children; name rules;
  leaf classes;
- own files (5.5): `RetroSystem` -> `Systems/{Name}.retrosystem.json`, `ScraperSystem` ->
  `Scraped/{Name}.scrapersystem.json`;
- enums that are stored in the scrape cache (`GameImageMediaType`, `SystemImageMediaType`, media `Source`,
  `RegionEnum`) keep the order of survey 4.2 exactly, with a test that pins every integer;
- systems are referred to by system-table id (string), never by an enum;
- references: `ScraperSystem` -> `RetroSystem`, `ScraperGame` -> `RetroGame`, `ScraperGameMixConfig` ->
  `MixImage`, `MixLayer` -> media source, `ScraperGameMedia.ConfigRef`, `RetroGame` -> its source items (one
  reference per media field as before, plus the ROM);
- create-completers: a new `RetroProject` gets `GamesData` (`GamesConfig`, `RetroSystems`), `ScraperData`
  (`ScraperConfig`, `ScrapedData`, `MixData` with `MixMediaSources`) and `Destinations`; these fixed containers
  cannot be deleted, renamed or duplicated;
- `MixLayer` components `MixTransform` and `MixDisplay`; the image operations (`ImageClip`, `ImageResize`,
  `ImageTransform`) as data only. Shader classes are not ported. A solid-colour layer (5.7) is data here and
  drawn in stage 8.
- Not in this stage: automatic creation of `ScraperGame`s (5.3) - it arrives with import in stage 3; here they
  can be added by hand.

### Step 4 - System table

- `App/Assets/Data/Systems.json` (plan 6): `Id`, `CacheId`, `DisplayName`, `ScreenScraperId`, `LaunchBoxName`,
  `PixelcadeId`, `Extensions`, `Category`, flags. The first 40 entries reproduce the old platform enum exactly
  (survey 4.2); values come from the old sources' tables. More systems may be added with new `CacheId`s.
- `App/Src/Systems`: `RetroSystemTable` (loads the file, lookup by `Id` and by `CacheId`, validation: unique
  ids, unique cache ids, the pinned first 40) with tests.
- A system-picker property widget (searchable dropdown showing display names, storing the id), used by
  `RetroSystem.System` and the scraper configuration's system lists; "Add Systems..." on `RetroSystems` that
  creates a `RetroSystem` for each system ticked in a list.

### Step 5 - Tests and measurement

- Every class round-trips (create with non-default values, save, load, compare); own-file layout on disk;
  reference fix-up across files (a `ScraperGame` in `Scraped/x` pointing at a `RetroGame` in `Systems/x`);
  deleting a `RetroGame` clears the reference and undo restores it; a new project has the fixed containers.
- Performance: a generated project of 50,000 games over 40 systems with 300,000 media records; load, full save
  and one-game-changed save times in Debug and Release, recorded in `Docs/Design/ProjectData.md` together with
  the decision (child items or the compact fallback of plan 5.5).
- Headless draw-list check of the main window on the test project, recorded under `App/Tests/Expected`.

### Step 6 - Documentation

`Docs/Design/ProjectData.md` (the data model as built, file layout, measurements); `CLAUDE.md` (language, build
commands, layout table incl. `App/Tests`, `Tools`, `Build`; conventions); `README.md` with build steps.

## Status

- [x] Step 1 - library support (other repository: application support, save and load cost, lazy change tracking)
- [x] Step 2 - build and shell
- [x] Step 3 - data classes (the class-level tests of Step 5's first bullet are in too)
- [x] Step 4 - system table, picker, Add Systems
  - table loader, run-time service, picker widget and the Add Systems command with its dialog are built and tested; the command is wired
    into the program (Step 4c decisions)
- [x] Step 5 - tests and measurement
  - measurement done (`RetroManagerPerf`, results in `Docs/Design/ProjectData.md`); headless recording done (`RetroManagerDrawListCheck`)
- [x] Step 6 - documentation (`Docs/Design/ProjectData.md`, `CLAUDE.md`, `README.md`)
- [ ] Exit: `Tools\Build.ps1 -Preset Win64-Debug -Test` passes here and in the library; the user has built a
      project in the UI and agreed

## Notes / Open questions

- Commit policy (user, 2026-12-21): interim local commits of verified steps are fine; the stage's final commit
  and every push wait for the user's request.
- The old sources (`RetroTools`) and the scrape cache copy are read-only references on the development machine;
  nothing is copied from them except table values and class / property definitions rewritten for this library.
- The application icon and the `App/Assets` lookup are hooked up (Step 4b decisions); the icon is an original cartridge drawing.

### Step 2 decisions

- Targets: `RetroManagerCore` (static, UI-free, links `GDSerialization`; holds `App/Src/Data`: `RetroProject`, `RetroApplication`),
  `RetroManager` (the program, `App/Src/RetroManager/Main.cpp`, GUI subsystem), `RetroManagerTests` (doctest, `App/Tests`).
  Program and tests link `RetroManagerCore` as a whole archive, because the classes register from static initialisers.
- The library is added with `add_subdirectory` (tests and apps off). It is found at `../GenericDataEditor`; the cache
  variable (or environment variable) `GENERIC_DATA_EDITOR_ROOT` overrides it. CMake stops with a message when the library
  or its `External/SDL3` is missing (pointing at the library's `Tools/FetchDependencies.ps1`).
- `RetroProject` derives from `GDProject` (as the library's `TestProject`); the application `RetroManager` is registered
  with description version 1 / breaking version 1 (`RetroApplication.h`).
- ctest entries: `RetroManagerTests`, `RetroManagerHeadless` (`--headless 3` on `App/Tests/Data/SmallProject`).
- Run: `Tools\Build.ps1 -Preset Win64-Debug -Test` (`-LibraryRoot <folder>` to override the library); start the program
  with `Build\Win64-Debug\Bin\RetroManager.exe`.

### Step 3 decisions

- **Namespace**: the data classes, enums and `RetroApplication` are in `namespace RetroManager`; the `GD_*` macros work there
  as long as the library names they expect unqualified (`GDItem`, `GDProject`, `GDComponent`, `Color`, `Vector2` ...) are
  brought in with using-declarations, which `App/Src/Data/RetroDataBase.h` does. The include root of `RetroManagerCore` is `App/Src`
  (`#include "Data/Games/RetroGame.h"`). The CMake source lists are globs (`CONFIGURE_DEPENDS`).
- **Abstract bases mirroring the old shared property sets**: `RetroFilesSource` (two sources), `ScraperMediaConfig` (anything a
  `MixLayer.MediaConfig` may refer to), `MediaFallback`, `GameMediaSourceConfig` / `SystemMediaSourceConfig` (the old names; they
  carry `MediaType`), `ScraperMedia` (cache-record fields of game and system media), `MixCanvas` (`CanvasPixelSize`),
  `ImageOperation`. `MixImageFallback` derives from `MixCanvas`, not `MixImage` as before, and `ScraperGameMediaFallback`
  / `ScraperGameMediaConfig` / `MixGameMediaSource` are siblings, because the library accepts a child when its class *derives
  from* an allowed class: with the old derivation a media config would have been allowed under itself and a fallback mix wherever a mix is.
- **Create completers**: SUPERSEDED by Step 4b (`GD_CLASS_FIXED`; `RetroCreateCompleters` and `RetroProject::OnCreated` are gone). A new `MixLayer`
  needs no completer: `Transform` (`MixTransform`) and `Display` (`MixDisplay`) are required components.
- **Game name**: `RetroGame` uses the item's own `Name` as the game name (the library's `GDObject` already has a `Name` property
  that cannot be redeclared); the class is `GD_NAME_UNIQUE(false)` so two games may share a name. The old read-only metadata
  fields are editable now (the user may type a value, plan 5.3); hashes, device state and the source references stay read-only.
- **Origins**: one property, `MetadataOrigins`, a read-only dictionary field name -> `MetadataOrigin {Source, Scraped, User}`
  (group "Origins"); a field not listed came from the source.
- **Source references of `RetroGame`** are `SourceForRom`, `SourceForImagePath` ... (16, `GD_REFERENCE` to `RetroFilesSource`); `RetroFolderSource`'s folder is
  `FolderPath` (old `ShareFolder`: it may be a plain ROM folder). Marquee path properties are gone from the games side as in 5.2;
  `MarqueePath` (the gamelist marquee) stays.
- **Solid-colour layer**: `MixLayer.Kind` (`MixLayerKind {Media, SolidColor}`) plus `FillColor` (`Color`, default opaque black).
- **Pixelcade**: `MediaSource` (what the cache stores) gains `Pixelcade` = 4 at the end, and `ImageSource` (the media slot's
  preference) gains `PixelcadeOnly` at the end. Plan 5.7 records a Pixelcade match as `Local` in the cache; the value 4 is for
  records that are not written to the cache.
- **Enums**: all in `App/Src/Data/RetroEnums.h`, `k` prefix dropped. Checked against the old `RetroScraperMedia.h`: the order
  of `GameImageMediaType` (0..44), `SystemImageMediaType` (0..14), `MediaSource` (0..3) and `RegionEnum` (0..4) is identical to survey 4.2.
  `DimensionMatchMode` is the enum `DimensionMatch` (a property cannot share its enum's name); the old `SystemType` is `SystemCategory`,
  `TextureFilterEnum` is `TextureFilterMode`, `MediaPriority`, `SizeFitMode`, `ClipAnchor`, `ResizeMethod` as before.
- **Types**: the old `QPoint` / `QVector2D` properties (`PreferredDimensions`, `CanvasPixelSize`, clip `Size`, transform vectors) are `Vector2` (floats).
  `ProcessedImageTags` stays (hidden dictionary) on `ScraperGame`.
- **Not done**: the old read-only "Info" counters (not serialised there either) and `GD_NAME_FROM` (the library does not keep
  the name in step with a property); the fixed containers are protected since Step 4b.
- **Tests** (`App/Tests`, `Support/` holds the helpers): `RetroEnumsTests`, `RetroClassTests` (allowed-children table, leaf, abstract,
  own-file patterns, icons from the library's manifest, group + tooltip on every property), `RetroRoundTripTests` (all properties of all classes, driven by the class
  description), `RetroProjectFilesTests` (file layout, cross-file references, delete / undo), `RetroCreateTests`, `SmallProjectTests`.
  `App/Tests/Data/SmallProject` is written by `TestProjectBuilder`; regenerate it with `RETROMANAGER_WRITE_SMALLPROJECT=1 RetroManagerTests`.

### Step 4a / 5a decisions

- **System table** (`App/Src/Systems`, part of `RetroManagerCore`): `RetroSystemInfo` (one entry), `RetroSystemTable` (plain value; `Load(file)`,
  `LoadText(text)`, `Systems()`, `Find(id)`, `FindByCacheId(n)`, `DisplayName(id)` falling back to the id). Validation follows Step 4 plus: every
  error names the entry, wrong member types are errors, unknown keys are ignored. There is no process-wide accessor yet and the file is not located
  at run time; the application step owns both. Tests get the folder from the compile definition `RETRO_ASSETS_DIR` (`App/Assets`).
- **Category** is its own enum `RetroSystemCategory {Console, Handheld, Computer, Arcade, Engine}` (what `Systems.json` uses), not the
  `SystemCategory` of `RetroEnums.h`, which is the scraper configuration's filter (`All`, `Pinball`, `Other`, no `Engine`). Mapping between them
  is left to the step that needs it.
- **Pinned entries**: the first 39 entries are pinned in the test (cache id, id, ScreenScraper id); the 40th entry of Step 4's "first 40" is not
  pinned yet (the list for this step had 39).
- **Measurement program** `RetroManagerPerf` (`App/Tests/Perf`, not in ctest, not built into the test executable): the generator is
  `App/Tests/Support/LargeProjectBuilder` (no doctest, so both executables use it; small-size smoke test in `LargeProjectTests.cpp`).
  The load phase runs in a child process of the program so that its peak memory is its own. The scratch folder is in the system temp folder and is
  deleted unless `--keep`. `--breakdown` adds a timer breakdown of the load.
- Results, the targets and the analysis are in `Docs/Design/ProjectData.md`. The decision between child items and the compact fallback of plan 5.5
  is left to the user (see there); nothing of the fallback is implemented.

### Step 4b decisions

- **Fixed containers**: `GamesData`, `GamesConfig`, `RetroSystems`, `ScraperData`, `ScraperConfig`, `ScrapedData`, `MixData`, `MixMediaSources` and
  `Destinations` carry `GD_CLASS_FIXED`; the library creates them with their parent (a new project's root through `GDCreateCompleters::CompleteRoot`,
  and when a loaded file lacks them, not marked modified). `RetroCreateCompleters` and `RetroProject::OnCreated` were deleted (nothing in them did
  more than create these containers). Their item names are the class display names. Tests (`RetroCreateTests`): exactly once and named after the
  display names, saved and loaded, a hand-written minimal project file loads with them and is not dirty, a second one is refused, none can be removed or
  renamed. Test code makes a new root with `Tests/Support/TestNewProject::Create(document)` (registry + `CompleteRoot`). `App/Tests/Data/SmallProject` is
  unchanged: it loads identically and was not regenerated.
- **Application assets**: `App/Assets` is the application asset folder (`launch.buildTimeApplicationAssetsRoot` = the source tree, else `App/Assets` found
  from the executable upwards; `RetroStartup::AssetsFolderName`). `Icons/AppIcon.svg` (an original cartridge) is the window icon. Four original class icons
  in `Icons/20|24` (`retro_console`, `retro_dpad`, `retro_tray`, `retro_picture`) with `Icons/Remap.json` mapping the logical names `system`, `game`,
  `destination`, `mix_image`; used by `RetroSystem` / `ScraperSystem`, `RetroGame`, `Destination`, `MixImage`. `Assets/README.md` records that they are
  original work under the MIT licence. `RetroClassTests` accepts the application's remap keys and checks both sizes exist.
- **System table at run time**: `RetroSystemTableService` (Core, static; `Load(<assets>/Data)`, `Table()`, `HasTable()`, `Set` / `Clear` for tests).
  `RetroStartup::Prepare` (program, start of `main()`) registers the widgets and finds the asset folder with `GDEAssetsLocator::FindApplicationAssets`, the same
  call the launcher makes for its own use. A failure is logged as an error and the program starts with an empty table. The success line is
  "System table: N systems loaded" without a path, because the draw-list check records the output panel.
- **System picker** (`RetroSystem`): description side `RetroDescriptionWidgets::Register()` (Core; start of `main()`, `TestMain`, perf and UI test mains),
  editor side `RetroViewWidgets::Register()` (`App/Src/Views`). The library has no searchable dropdown (`GDEDropdown` is a plain popup list and the
  ComboBox / List choice sources carry no display labels), so `RetroSystemRow` is a read-only field showing "Display Name (id)" plus a button that opens
  `RetroSystemPickerDialog` (search field over a list sorted by display name; double click, Return or OK chooses). The id is stored; an id the table does
  not know shows as "<id> (unknown system)". Without a table the row is a plain editable text field (tooltip explains). The factory gives a whole list
  property the widget named by its attribute, so the creator returns the library's `GDECollectionRow` for a list; the library passes the attribute down to
  the elements, which therefore get `RetroSystemRow` (works, tested). `RetroSystem.System` and `ScraperSystemConfig.SpecificSystems` use it.
- **Add Systems**: UI-free `RetroSystemAdder` (`MissingSystems`, `Add` as one `GDTransaction`: item name = id, System = id, IsIncluded = true; unknown id changes
  nothing; ids already present are skipped), `RetroSystemLabels` (labels, sorting, search), dialog `RetroAddSystemsDialog` (check boxes under category headings,
  search, Select All / None on the shown ones, ticks survive a search, OK enabled while something is ticked), `RetroEditorExtensions::Install(editor)` (command
  `Retro.AddSystems`, application menu "Retro" before Help). Library gaps, so NOT reachable from the program yet (nothing is registered from
  `main()` except the widgets): (1) `GDEEditorLaunchOptions` has no "editor created" hook; needed:
  `using EditorReady = void (*)(GDEEditorApplication&); EditorReady onEditorCreated = nullptr;` called by `GDEEditorLauncher::RunWith` right after
  `GDEEditorApplication::Create` succeeds (before the project opens), where the program would call `RetroEditorExtensions::Install`. (2) `GDEProjectTree` has
  only `AddQuickAdd` for its context menu; needed: a way to add a command entry for an item class, for example
  `AddContextCommand(std::string commandId, std::string itemClass)` which `BuildMenu` shows as a command item for an item of that class (here `RetroSystems`).
- **Layout**: `RetroManagerUi` (static library, `App/Src/Views`), `RetroManager` (`App/Src/RetroManager`: `Main.cpp`, `RetroStartup`), `RetroManagerUiTests`
  (`App/Tests/Ui`, a real editor under the dummy video driver on a copy of SmallProject, its own main). The test `Screenshot of the Add Systems dialog...`
  writes `AddSystems.bmp` when `RETRO_UI_SCREENSHOT_DIR` is set.
- **Headless recording**: ctest `RetroManagerDrawListCheck` (`--draw-list-check App/Tests/Expected/HeadlessEditor --select "Games/Systems/snes/Example Quest"
  --select-second "Scraper/Mixes/Marquee Mix/Logo"` on SmallProject); `Tools/HeadlessCheck.ps1 [-WriteExpected]` records / compares it. The expected files are LF
  and hold no machine path; Debug and Release record the same text.

### Step 4c decisions (wiring Add Systems; library Step 3c)

- The library now has `GDEEditorLaunchOptions::onEditorCreated` and `GDEProjectTree::AddContextCommand` (library task document, Step 3c). `main()` sets
  `launch.onEditorCreated = &RetroStartup::OnEditorCreated`, which calls `RetroEditorExtensions::Install(editor)`; the launcher reloads the keymaps afterwards.
- `Install` registers `Retro.AddSystems` (the id is unchanged), adds the application menu **Collection** (was "Retro"; it holds Add Systems for now, later stages
  add Import, Filter and Export) before Help, and the context command `Retro.AddSystems` for the class `RetroSystems` (shown for a single selected Systems
  container). `RetroEditorExtensions::MenuName` is "Collection".
- Tests (`RetroAddSystemsTests`): the Collection menu exists and holds the command, no "Retro" menu; the context menu of `Games/Systems` holds the command,
  that of `Games/Systems/snes` and `Games` does not.
- `App/Tests/Expected/HeadlessEditor` was recorded again: the only differences in both files are the new menu-bar entry "Collection" and the shifted
  "Help" entry (text and mnemonic underline).

### Later notes

- **Pixelcade ids** are fixed data in `Systems.json` (user, 2026-12-21: they are a fixed list and should not be typed per system). The old
  tools had no table, so the 28 ids were taken from the file-name prefixes of the user's Pixelcade marquee folder and the ids typed in the
  old projects; `gba` has no marquee files there and is unconfirmed. An id can contain a hyphen (`sega_sg-1000`): match files by known
  prefix. Prefixes in that folder with no system in the table yet: pinball tables, `nec_supergrafx`, `n64dd`, Tiger handhelds, Game & Watch.
- **Project size** (user, 2026-12-21): a working project holds on the order of 50,000 imported games of which a few thousand are selected,
  scraped and exported. The measurement's shape B is that size; the library was changed twice to meet it (`Docs/Design/ProjectData.md`).
- **Old projects**: nine of the user's old project files were checked against the data classes (read only); every property has a home.
  What the import of old projects must handle is in `Docs/PlanningDocs/SourceSurvey.md` 3.5.
- **Carried to later stages**: a searchable dropdown in the library (the system picker is a field plus a dialog); the systems after the first
  39 and all ROM extensions in `Systems.json` are unconfirmed; game names contain `/` and `:` (check item names and tree paths when importing,
  stage 3); automatic creation of `ScraperGame`s (stage 3).

