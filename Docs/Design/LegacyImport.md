# Importing a project of the old tools

`File > Import Legacy Project...` reads one BatoceraManager project (`.batoceraproj`) and, optionally, one RetroScraper project (`.scraperproj`)
and writes a **new** RetroManager project. The old files are opened for reading only and are never changed; nothing else on disk is read (no
images, no ROM folders, no scrape cache, no network). The real projects live on another machine: every path is kept exactly as the old file wrote
it, and nothing has to exist.

The plan (D9, stage 10 item 3) gives the intent; this document is the specification the tests check and the thing to read when something does not
come across. Where the survey (`Docs/PlanningDocs/SourceSurvey.md`) and the old code disagree, the old code wins; the places are listed at the end.

## Stages

All of it is in `RetroManagerCore` (`App/Src/Import/Legacy/`), without a window:

| Stage | Class | What it does |
|---|---|---|
| Read BatoceraManager's file | `LegacyBatoceraReader` | JSON (old GenericData format) to `LegacyBatoceraProject`: sources, systems and games as plain values |
| Read RetroScraper's file | `LegacyScraperReader` | JSON to `LegacyScraperProject`: configuration and mixes as `LegacyObject` trees, scraped systems / games / media as plain values |
| Convert | `LegacyConverter` | The legacy values to the objects of a new project in a `GDDocument`, in slices (one system or one small unit per slice) |
| Save | `LegacyImportRunner` | The project is written into a hidden sibling folder, then the folder is renamed to the chosen one |
| Report | `LegacyReport`, `LegacyReportText` | Per kind: read, converted, skipped and why; the first few examples; notes |

`LegacyImportRunner` runs the stages one after the other (`Step(budget)` for the job under the progress dialog, `RunAll()` for tests).

## What the old files look like

The old tools stored a project in the Qt data editor's JSON (`QTJsonSerialize`): one object per item with `$type`, the item name as `GDEName`
(older files `objectName`), `UniqueId`, housekeeping keys (`ChildOrderVal`, `CreatedBy`, `CreationDate`, `LastModifiedBy`, `LastModifiedDate`,
`CurrentFilename`, `Comments`) and `Children`, all in file order; `Components` for a mix layer. Values: booleans as the **strings** `"true"` /
`"false"` (a real JSON bool or a number is accepted as well), 32-bit integers and floats as numbers, 64-bit values (`FileSize`, `UniqueId`) as
`"0x%016x"` strings (older ids decimal), enums by their name (`kBoxFront`), a vector or point as `{"x":..,"y":..}`, a reference as the decimal
`UniqueId` of its target as a string, a dictionary as an object. Strings that are empty are not written; every other property is written even when
it has its default. The reader accepts what the loader accepted: an id as hex or decimal, an enum by name (with or without the `k`, any case) or
by number, a bool in any of the forms above.

## The mapping

`kind` is the class name the report uses. "carried" means the value is in the new project; "skipped" means it is counted in the report with the
reason.

### Project (`.batoceraproj`)

| Old | New | Notes |
|---|---|---|
| `BatoceraProject.ProjectName` | not carried | the new project is named in the dialog (`RetroProject.Name` and `ProjectName`) |
| `BatoceraProject.PixelcadeMarqueesSourcePath` | `ScraperConfig.PixelcadeMarqueesPath` | plan 5.7 |
| `BatoceraProject.TargetRomsPath` | `Destination` "Legacy target roms" | see Destinations |
| `BatoceraProject.UsesHighResMarquees`, `CreatedMarqueesSourcePath` | skipped: marquees are a mix now (plan 5.7, D18) | |
| `BatoceraProject.LaunchBoxDataPath` | skipped: it is `{ScrapeCacheRoot}/LaunchBox` | |
| `BatoceraConfig` | the existing `GamesConfig` | no properties |
| `BatoceraPlatform` (and `.Platform`) | skipped: a system exists because a `BatoceraSystem` object exists | |

### Sources

| Old | New | Notes |
|---|---|---|
| `BatoceraImageRef` | `RetroImageSource` | in file order (the order is the priority) |
| `BatoceraImageRef.Filename` | `RetroImageSource.Filename` | as written |
| `BatoceraShareRef` | `RetroFolderSource` | |
| `BatoceraShareRef.ShareFolder` | `RetroFolderSource.FolderPath` | as written |
| `UseInImport`, `UseForRoms`, `UseForMetaData`, `MediaSearchPattern`, `MetaDataMode` | the same names | missing: the old defaults (`UseInImport` true, `MetaDataMode` Include) |
| `UseForShare` | `RetroFilesSource.UseForBios` | survey 3.5 and plan 5.2: the share donor is the BIOS source |
| `BatoceraImageRef.UseForBoot` | skipped: image building was dropped | |
| `MetaDataMapEntry.SrcTag`, `DstTag` | `MetaDataMapEntry.SrcTag`, `DstTag` | children of their source, in order |

A share entry that was an old scraper output folder (survey 3.5) is a source like the others; the user can switch off `UseInImport` for it.

### Systems and games

| Old | New | Notes |
|---|---|---|
| `BatoceraSystem` (item name = roms folder) | `RetroSystem` (name and `System` = system-table id) | looked up by the table's id, then by the name in lower case. A name the table does not know: the system and its games are skipped, reported by name and game count; no id is ever invented |
| a `BatoceraSystem` nested in another (three old files hold a second `c64`) | merged into the system of the same id | |
| two systems of one id | merged: the games of the second follow those of the first | |
| `BatoceraSystem.IsIncluded`, `MaxGamesToKeep` | `RetroSystem.IsIncluded`, `MaxGamesToKeep` | |
| `BatoceraSystem.PixelcadeID`, `PixelcadeMarqueePath` | skipped: the system table knows the id, marquees are matched by the scraper | |
| `BatoceraGame` | `RetroGame` | file order kept |
| `BatoceraGame.Name` | the item name and `RetroGame` name | when `Name` is empty, `GDEName` (survey 3.5: `GDEName` is a tree label made unique) |
| `IsIncluded`, `MakeFavorite`, `MakeKidGame`, `OurRanking`, `RomPath` | the same names | `RomPath` as written |
| `Description`, `Rating`, `Developer`, `Publisher`, `Genre`, `GenreId`, `Players`, `Language`, `Region`, `PlayMode`, `Family`, `ArcadeSystemName`, `SortName`, `Tags`, `ScreenScraperId`, `GameId`, `Crc32`, `Md5`, `CheevosHash`, `CheevosId` | the same names | origin: none listed, which means "from the source" (plan 5.3); a later scrape may replace them |
| `ReleaseDate`, `LastPlayed` | the same names | normalised to `yyyyMMddThhmmss` by the import's own rule (`GameListValues::NormalizeDate`); a text it cannot read is kept as written |
| `IsFavorite`, `IsHidden`, `IsKidGame`, `PlayCount`, `GameTime`, `MultiDisk` | the same names | device state |
| the 15 media paths (`ImagePath` ... `ManualPath`) | the same names | a relative path without the leading `./` gets it (survey 3.5); an absolute path, `./` or `../` is kept |
| `CustomMediaPaths` | `CustomMediaPaths` | |
| the 16 `SourceImageFor...` references | `SourceFor...` | by the old id of the source; a source that is not in the file: empty, counted |
| `ContentHash`, `PixelcadeMarqueePath`, `GeneratedMarqueePath` | skipped: never populated / marquees are a mix now | counted when not empty |
| two games of a system with one ROM path | both are imported; the **first** one is the one scraper games are matched to | counted ("duplicate ROM path") |

`MetadataOrigins` is left empty: every value came from a source gamelist.

### Destinations (D25: folders only)

The old BatoceraManager kept no destination in the project (its export asked for a folder each time). The two folders that were the old output
become a `Destination` of kind `LocalFolder`, nothing is ever written to them by the import:

| Old | New |
|---|---|
| `RetroScraperProject.OutputGameLocationRoot` | `Destination` "Legacy scraper output" |
| `BatoceraProject.TargetRomsPath` | `Destination` "Legacy target roms" |

`RootPath` is the folder that contains `roms`: when the old path ends in `roms` its parent is used, otherwise the path as written (an export then
creates `roms` below it) and the report says to check it. A path that ends in `.img` was a disk image: skipped and reported (D25). The same folder
named twice is one destination. `ReferenceGameLocationRoot` is skipped (the games come from the project).

### Scraper (`.scraperproj`)

| Old | New | Notes |
|---|---|---|
| `RetroScraperProject.ImageCacheRoot` (old name `DownloadedImageCacheRoot`) | `RetroProject.ScrapeCacheRoot` | as written; the report says to check it |
| `RetroScraperConfig.RegionPriority`, `DefaultSource`, `ScreenScraperCacheRefreshDays` | `ScraperConfig` same names | |
| `RetroScraperSystemConfig` | `ScraperSystemConfig` | name as written |
| `.SpecificSystems` (platform names) | `.SpecificSystems` (system ids) | by the old platform number (the cache id of the system table), a platform the table does not know is dropped and counted |
| `.Category` | `.Category` | |
| `RetroScraperGameConfig` | `ScraperGameConfig` | |
| `RetroScraperGameMediaConfig` | `ScraperGameMediaConfig` | `MediaType`, `Source`, `RegionOverride`, `PreferredDimensions`, `DimensionTolerance`, `DimensionMatchMode`, `OutputTag`, `Priority` |
| `GameMediaFallback` | `ScraperGameMediaFallback` | |
| `SystemMediaFallback` | `ScraperSystemMediaFallback` | |
| `StaticFileFallback` | `StaticFileFallback` | `MediaFile` as written |
| `RetroScraperSystemMediaConfig` | `ScraperSystemMediaConfig` | |
| `RetroScraperGameMixConfig` | `ScraperGameMixConfig` | `OutputTag`; `Mix` by the old id of the mix; a mix that is not in the file: empty, counted |
| `ShaderProcessedGameImageConfig`, `ProcessedGameImageConfig` | skipped: shaders are not ported (plan 5.3), with everything below them | counted by class |
| `RetroScraperSystem` (`System` platform) | `ScraperSystem` | needs a `RetroSystem` of that id in the new project; otherwise the system and its games are skipped, reported |
| `RetroScraperGame` | `ScraperGame` | matched by ROM path, see below |
| `.GameName` | `.CacheName` | **the name the cache stored the records under** |
| `.ScreenScraperGameId` | `.ScreenScraperGameId` | |
| `.Crc32`, `.Md5` | the matched `RetroGame`'s `Crc32` / `Md5` when those are empty | counted |
| `.RomPath` | used for matching only | |
| `.ProcessedImageTags` | skipped: staleness tags of generated pictures, which are composed live now (D29) | |
| `RetroScraperGameMedia` | `ScraperGameMedia` | `SourceUrl`, `Crc`, `Region`, `StorageLocation`, `FileSize`, `Source`, `MediaType`, `Locked`, `HasAlternatives` carried; `ConfigRef` by the old id of the slot |
| `RetroScraperSystemMedia` | `ScraperSystemMedia` | |
| `RetroScraperGameMedia.Locked` | `Locked` | locked picks keep their place |
| a media record with source `kLocal` | the same, `Source` Local | the absolute storage location is kept as written |

### Mixes

| Old | New | Notes |
|---|---|---|
| `MixData` | the existing `MixData` | |
| `MixImage`, `.CanvasPixelSize` | `MixImage`, `.CanvasPixelSize` | |
| `MixImageFallback` | `MixImageFallback` | |
| `MixLayer`, `.TextureFilter` | `MixLayer`, `.TextureFilter` (`Kind` Media) | |
| `MixLayer.MediaConfig` | `MixLayer.MediaConfig` | by the old id; a target that is not in the new project (for instance a skipped shader slot): empty, counted |
| components `GDETransformComponent` (`Pos`, `Anchor`, `Origin`, `Rotation`, `Scale`, `SizeMode`, `FitSize`) | `MixTransform` | |
| `GDEDisplayComponent` (`Visible`, `Opacity`, `ZIndex`) | `MixDisplay` | |
| `GDEImageClip` (`Anchor`, `Size`), `GDEImageResize` (`Method`, `TargetWidth`, `TargetHeight`, `ScaleWidth`, `ScaleHeight`), `GDEImageTransform` (`Translation`, `Rotation`) | `ImageClip`, `ImageResize`, `ImageTransform` | |
| `ShaderEffectImageOp` | skipped: shaders are not ported | |
| `MixMediaSources` | the existing `MixMediaSources` | |
| `MixGameMediaSource`, `MixSystemMediaSource` | the same classes | with their fallbacks, shared or embedded in a layer |
| `RetroScraperStaticImageConfig.ImagePath` | `ScraperStaticImageConfig.ImagePath` | |

### Anything else

An unknown class under a known parent is skipped and counted by class (with its children); an unknown property of a known class is counted as
"Class.Property" and ignored. Neither is an error. Housekeeping keys are ignored without counting. `BatoceraPlatform` objects are listed in the report as not carried (a system is in the new project
because it has games, not because it is listed).

## Matching scraper games to games

For each scraper system the games are indexed once by ROM path (a hash map, so the whole conversion is linear). A scraper game is matched to the
game of the same system whose `RomPath` is equal after one normalisation of both sides for the lookup only: backslashes become `/` and a leading
`./` is removed. When no game matches exactly, a match that differs only in letter case is accepted when exactly one game has it (counted
separately). The first game of a ROM path wins. A scraper game without a game is skipped and counted with the first few ROM paths; so is a scraper
system the project has no `RetroSystem` for.

Everything below the scraper game (its media) comes with it; a scraper game that matched becomes a `ScraperGame` whether or not the game is
included (the old RetroScraper scraped included games only, but the locked picks of an excluded game should survive).

## The report

Shown in the Output panel when the import ends (and returned as text from `LegacyReportText::Format`):

```
Import Legacy Project: done, 3 systems, 12 games, 7 scraper games, 14 media records
  BatoceraSystem: read 4, converted 3, skipped 1
  BatoceraGame: read 14, converted 12, skipped 2
  ...
  skipped: BatoceraSystem: system 'xyz' is not in the system table (2 games), first: xyz
  skipped: RetroScraperGame: no game with the ROM path in system snes (1), first: ./gone.sfc
  note: Check the scrape cache folder: it is carried over as written
```

Lines that start with `  skipped:` / `  problem:` are shown as warnings (`RetroJobLog`). The first three examples of each reason are given, by system id
and ROM file name or item name; counts are per kind.

## Cancel and failure

The new project is written into a hidden folder next to the chosen one and the folder is renamed only when the save succeeded. Cancel (or a
failure) removes the hidden folder; the chosen folder is not created and nothing of the old files changes. The cancel is checked between slices
of the conversion and before the save; the save itself (a few seconds for a large project) is not interrupted.

## How to run it

1. `File > Import Legacy Project...`
2. Choose the `.batoceraproj` (required) and, if there is one, the `.scraperproj` of the same collection.
3. Choose the folder for the new project (it must not hold a project, and must not be the folder of an old file) and its name.
4. Import. The new project opens; read the report in the Output panel.

## Measured

`RETRO_PERF=1 RetroManagerTests -tc="Legacy import*"` (Release) writes made-up files of 30 systems with 50,010 games and as many scraper games with three
media records each (55 MB and 57 MB) and imports them: 7.7 s in all, 3.9 s to read and convert and 3.9 s to save and rename. Scraper games are
matched through a hash map by ROM path (the made-up scraper games come in the reverse order of the games), so the work is linear.

## Limits

- Everything is read into memory first (a 45 MB file of 17,000 games takes about 200 MB while it converts).
- Old enum values the new model has no name for (a number out of range) fall back to the default of the property and are counted.
- A media record whose slot was removed from the old configuration keeps an empty `ConfigRef`; the new project will judge it at the next scrape.
- Nothing is verified against the user's real projects yet: the format was written down from the old serialiser's code and from a look at the
  structure of real files (survey 3.5). The first real run is the real check.

## Where the old code and the survey differ

The old code was read for the import; where it and the survey (3.5) say different things the old code wins:

- The survey names the item name `GDEName` only; the old loader also accepts `objectName` (older files): the reader does too.
- `TargetRomsPath` is a property of `BatoceraProject` in the old code but is not in the survey's property list; it becomes a destination (above).
- `ProcessedGameImageConfig`, the base class of the shader configuration, is not in the survey's class list; it is skipped like its subclass.
- The old enum of a platform is a number in the system table (`CacheId`) and a name in the file; both are read.
