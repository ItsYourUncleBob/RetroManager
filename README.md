# RetroManager

A manager for games and game media for EmulationStation based systems: Batocera, Knulli, RetroBat and Recalbox.
It builds curated collections from large ROM sets: import the games, pick the ones worth keeping, scrape and
compose their media, and export the result in place to a local folder or to a device's share.

The project is in development. What exists today: the project data model, importing games from folders and
Batocera disk images, an image browser, offline identification of games from DAT files, and curation (filtering by
top-games lists, bulk commands, a games table), and exporting to a folder (ROMs, game lists, the sources' media, BIOS
files), scraping images from ScreenScraper and LaunchBox into a shared cache, views to check and correct the
scraped media, and mixes that compose several pictures of a game into one (marquees among them, with Pixelcade
marquees as a source), and exporting the scraped and composed media with the games.
The plan is in `Docs/PlanningDocs/RetroManagerPlan.md`.

## Requirements

- Windows 10 or 11, x64
- Visual Studio 2022 or later with the C++ desktop workload (MSVC, CMake 3.28 or later, Ninja)
- PowerShell 7
- The **GenericDataEditor** library, cloned next to this repository:

```
<some folder>/
  GenericDataEditor/
  RetroManager/
```

## Build

GenericDataEditor needs SDL3 and SDL3_ttf, which it downloads once into its own ignored `External/` folder:

```
..\GenericDataEditor\Tools\FetchDependencies.ps1
```

Then, from this folder:

```
Tools\Build.ps1 -Preset Win64-Debug          # or Win64-Release
Tools\Build.ps1 -Preset Win64-Debug -Test    # build and run the tests
```

The library is compiled as part of this build. If it is somewhere else, pass `-LibraryRoot <folder>`.

## Visual Studio

Use *File > Open > Folder* on the repository root, the folder that holds `CMakeLists.txt` and `CMakePresets.json` (not
`App\Src`). Choose the `Windows x64 Debug` configuration (`Win64-Debug`) and wait until CMake generation finishes. Then
pick `RetroManager.exe` as the startup item.

GenericDataEditor must be next to this repository. Its code is part of the build, so IntelliSense covers it too. Its files
are listed in the *CMake Targets* view of Solution Explorer, not in the folder view. The library can be opened on its own
the same way from its own root.

## Run

```
Build\Win64-Debug\Bin\RetroManager.exe [project folder]
```

A project is a folder: one `<name>.rmproj` file (JSON) plus one file per system under `Systems/` and `Scraped/`.
`File > New` starts an empty project; `Collection > Add Systems...` adds systems from the built-in system table.
`Collection > Hide Excluded` hides the systems and games that are not included (the project tree marks them with an
X and shows the number of included games beside each system and Games). Every command below is one `Edit > Undo`
step, and the long ones run under a progress dialog with a Cancel button that locks the window; their summaries are
in the Output panel.

**Importing** (`Docs/Design/Sources.md`, `Import.md`). Select the `Games Config` item and add sources in the project
tree: a folder with ROMs, game lists and media, or a disk image file of a Batocera share. Mark what each source
supplies (ROMs, metadata, BIOS) in its properties, then `Collection > Import Data` (or `Import New Games`,
`Prune Missing Games`, `Update Metadata` in the context menu of a system). A ROM folder is scanned beside its game
list, so games the list does not name are imported too. For a folder of ROM hacks or homebrew, add it as a further
source below your collection and switch on its `NewGamesNotIncluded`: its games arrive not included, for you to tick
the ones you want, and importing and list filtering do not mix them up with the originals.

**Browsing an image** (`Docs/Design/ImageBrowser.md`). `Collection > Browse Image...` (or right-click an image
source) opens the image: partitions, files, search, preview, and Export File... / Export Directory... to a folder
outside the project's folder sources. The image is never written.

**Identifying** (`Docs/Design/Identification.md`). `Collection > Compute Hashes` fills CRC-32, MD5 and SHA-1.
`Collection > Identify Games` (or the context menu of a system) then names the games from your own DAT files
(No-Intro, Redump or MAME, as Logiqx XML or clrmamepro text) and, after those, from a folder with the libretro
database: put the DAT files or folders in `DatPaths` and the libretro folder in `LibretroDatabasePath` of the Games
Config first. It sets `IdentifiedName`, `IdentifiedBy` and `DumpStatus`, and replaces a name only while it is still
the file name. No DAT file is bundled and nothing goes online.

**Filtering by a list** (`Docs/Design/Curation.md`). `Collection > Filter By List File...` (or the context menu of a
system) keeps the games that a list of top games names, in the list's order (one title per line, `#` comments, `:`
between aliases): the others are excluded, `OurRanking` is set, and a dialog shows the unmatched entries and the
matches that scored low. Set the folder of your lists in `Tools > Options...` (page Retro Manager, `TopListsFolder`).

**Curating.** Select systems (or games, or the `Systems` item) in the project tree, then `Collection > Curation`:
Include All, Exclude All, Exclude Low Rated, Order Alphabetically, Order By Ranking, Clear / Copy Favorites and
Clear / Copy Kid Games (the first five are in the context menu of a system too). They need a selection, and each
writes a line per system to the Output panel ("snes: 412 excluded, 316 kept"). Exclude Low Rated reads its
threshold, its keep list of companies and the unrated switch from `Tools > Options...` (page Retro Manager).

**The Games tab**, next to Table, History and Output, lists the games of the selected system with the columns Name,
Included, Ranking, Rating, Dump, Region, Source and ROM: click a header to sort (the project is not changed); Space, Return
on the Included cell, a double-click or the context menu toggles Included on the selected rows.

**RetroImageTool** (`Docs/Design/ImageTool.md`) is a console program that reads a disk image in place, read only, without
mounting or copying it: `partitions`, `list`, `hash`, `cat`, `extract` and `extract-tree` (named files, or a folder with include
and exclude patterns), with JSON lines on standard output, for scripts and agents. `merge-plan` and `merge-apply` add the games of
an image that a collection does not have: first a CSV plan to review, then a copy that overwrites nothing. It is built with every
preset; for one file that needs no runtime installed, build the static preset and copy the exe:

```
Tools\Build.ps1 -Preset Win64-Release-Static
Build\Win64-Release-Static\Bin\RetroImageTool.exe help
```

**Exporting** (`Docs/Design/Export.md`). Add a `Destination` under `Destinations` and set its `RootPath` to an existing
folder that holds (or will hold) `roms` and `bios`: a staging folder, or a device's share mapped as a folder. The
application never writes into a disk image and never creates the root folder. `Collection > Export` (or the context menu
of the destination): **Export Data** checks every file and writes what is new or changed since the last export,
**Export Metadata Only** and **Export Gamelists** leave the ROMs alone. A summary dialog shows what will be added,
replaced and removed (a table with the system, game and path of each file), the free space and any problems before
anything is written. The export records what it wrote in
`<root>/.retromanager/Manifest.json` and only ever replaces or removes files listed there, so saves, play state and
files it does not know stay; a file in the way is reported, not replaced. `gamelist.xml` is merged (a backup is kept
beside it), and with `KeepDeviceState` the device's play counts, favourites and kid-game flags win. BIOS files: mark a
Batocera source `UseForBios`; the list of console BIOS files is read from its `bios/readme.txt`. For arcade games set
`MameListXmlPath` of the Games Config to the output of `mame -listxml` of the device's MAME, or they are exported
without their parent, BIOS and device sets (a warning says so). For `fbneo` and `neogeo` set `FbneoListPath` to FBNeo's
own arcade list, the XML DAT that comes with FBNeo: it is asked first and knows sets that MAME does not, such as some
hacks. Nothing of that data is part of this repository.

**Exporting media.** With `ExportMedia` on, the export publishes the scraped pictures of every slot that has an
`OutputTag` and the pictures of every mix configuration with an `OutputTag`, to `roms/<system>/media/<tag>/<game's ROM
name>.<ext>`, and names them in `gamelist.xml` under `<tag>`; they replace the medium a source carries for the same
tag. Mix pictures are composed by the export itself, straight into the destination (the Media tab composes them in
place; nothing is stored in the project), as PNG files of the mix's canvas size. The plan dialog shows how many media
files are published from the scrape and how many pictures will be composed, with the sizes of the composed ones marked
"about" (the real size is known when they are written); a game with no complete layout for a mix gets nothing for it,
which the dialog notes without calling it a problem, and two configurations with one `OutputTag` are a serious problem.
An export writes a mix picture again only when the mix, its layers or the pictures they use changed.

**Scraping** (`Docs/Design/Scraping.md`, `ScrapeCache.md`, `ScreenScraper.md`, `LaunchBox.md`). Set `ScrapeCacheRoot` of
the project to an existing folder: the cache of downloaded images, in the format of the earlier RetroScraper tool, so
an existing cache can be used as it is. The slots to fill (media type, sources, wished size) are in the project's
scraper configuration. `Collection > Scrape` (or the context menu of the systems, a system or a game): **Scrape
Project**, **Scrape System**, **Scrape Game** and **Scrape System Images** fill the slots, from the cache first and
then from the services, and add the result to the scraped tree as one undo step; a summary goes to the Output panel
and the full report to `ScrapeReport.txt` beside the project file. **Download LaunchBox Data** fetches LaunchBox's
metadata file into the cache (about 100 MB; needed once, and again when you want newer data). **Fill ScreenScraper
Cache** asks ScreenScraper about the included games it has no answer for yet. **ScreenScraper Account...** tests and
stores your ScreenScraper login in Windows Credential Manager and shows the account's limits. ScreenScraper also
needs developer credentials (the program's, not your login), which are not part of this repository. To build a
program that can use ScreenScraper, register your own developer account with ScreenScraper (ask on its forum at
`https://www.screenscraper.fr`), then run `Tools\MakeDevCredentials.ps1`: it asks for your developer id and password
without showing them and writes `App/Src/Scraper/ScreenScraper/ScreenScraperDevCredentials.local.h`, which git
ignores and the next build compiles in (`ScreenScraperDevCredentials.local.h.example` shows its shape). A build
without that file works: ScreenScraper is reported as not configured and only LaunchBox is used.
`CacheDump` is a console program that lists and checks a cache (`CacheDump <cache folder> summary`).

**Looking at the media** (`Docs/Design/ScraperViews.md`). The **Media** tab, beside Games, shows the selected game's
slots as images (or as missing), and a selected system's own images. Right-click a cell (or double-click it):
**View Alternatives...** lists the other pictures the cache has and fetches more from the services while it is open;
Select takes one, Select and Make Preferred also pins it in the cache for later scrapes. **Use Local Image...** (or
a file dragged from Explorer onto the cell) uses a picture of your own, in place; **Add Local Media...** adds a
media type the game has none of yet; Lock keeps a slot from being replaced. `Collection > Scrape > Bulk
Classify...` shows one slot for all included games of the selected system, page by page, with the same actions. In
the project tree, `[H]`, `[M]` and `[L]` after a game or system say that media of high, medium or low priority is
missing (`Tools > Options...`, Show Missing Media Badges). Maintenance, in `Collection > Scrape`: **Re-evaluate
Best Matches** ranks the unlocked slots again with the current rules, **Verify Media Cache** removes the cache
records whose file is gone (never a file), **Update ScreenScraper Cache** asks ScreenScraper again about the games
whose answer is older than the configured number of days.

**Text metadata.** `Collection > Scrape > Scrape Project Metadata`, `Scrape System Metadata` and `Scrape Game Metadata` (also in the
project tree's context menu) fill the text of the games: description, release date, developer, publisher, genre, players,
rating and family, from ScreenScraper's answers (kept in the scrape cache; a game without one is asked once) and from
LaunchBox's `Metadata.xml` (`Download LaunchBox Data` first). LaunchBox alone works without a ScreenScraper account. In the
scraper configuration (group Metadata): `MetadataSource` says which source goes first (Any is ScreenScraper first, then
LaunchBox for what it left empty; the First values let the second source fill only the gaps; the Only values never ask the
other) and a system configuration can choose another source for its systems; `MetadataLanguages` lists the language of
the description (empty: English, then the language of the first region of the region priority that has a text);
`ScrapeGameNames` (off) lets the scrape replace a game's name with the source's, which has no region or revision tags.
**Keeping your own text:** a value you type in the property panel or in a cell of the Table panel is marked as yours (the
Origins group of the game shows it) and a scrape never replaces it. `Collection > Scrape > Forget User Edits` gives the text
fields of the selected games back to the scrape: the values stay, and the next Scrape Metadata may replace them. A scrape
is one undo step, the Output panel lists what was filled from where and the first games nothing was found for.

**Mixes and marquees** (`Docs/Design/Mixes.md`). A mix puts several pictures of a game together (a logo over fan art
on a 1920 x 360 marquee, say) and a game media configuration with an *output tag* names the result as that tag's
picture. The pictures are never stored: they are composed from what is scraped now wherever they are shown, and by
the export. Step by step:

1. Scrape the games.
2. Optional, for real marquees: select the scraper configuration in the project tree and set `PixelcadeMarqueesPath`
   (group Pixelcade) to the folder of marquee pictures, and give a game slot the source `PixelcadeOnly`.
3. Right-click **Mixes** in the project tree, **Add Marquee Mix**: this adds a ready-made "Marquee Mix" (the marquee,
   or the logo over fan art, or the logo over a colour) and a configuration that publishes it as `marquee`. It is one
   undo step; the Output panel says what was added and anything that needed care.
4. The **Mix** tab (beside Media) shows the mix for one game; drag a layer to move it, the corners to scale, and the
   handle above it to rotate. Choose the game and the layout at the top; a bar tells which sources are missing.
5. The **Media** tab shows one cell per mix that applies to the game's system, with its picture and which layout is
   used ("Marquee Mix", "fallback: Plain"), "Feeds another mix", or "Cannot be built: missing Logo". Double-click it
   (or right-click, **Edit Mix**) to open the Mix tab for that game.
6. After a scrape that found doubtful Pixelcade matches, `Collection > Scrape > Review Pixelcade Matches...` lists
   them page by page with their marquees: **Accept** uses it (and locks the slot), **Skip** leaves it, **Accept All
   Shown** takes the page. Accepting is undoable.

A small made-up project for trying things out is in `App/Tests/Data/SmallProject` (`Small.rmproj`). The tests compare
that folder byte for byte, and saving writes into the folder that is open, so never save into it: copy it somewhere
else first. A project that names real images or ROM folders belongs outside the repository, or in `LocalTestData/`,
which git ignores.

## Videos and manuals

A video or a manual is scraped like a picture, from ScreenScraper only. Add a slot to the scraper configuration (a game media slot with the
media type `Video`, `VideoNormalized` or `Manual`; LaunchBox and Pixelcade are ignored for these) and scrape. The file goes to the scrape
cache and the Media tab shows its kind, extension and size; the context menu has **Open in Default Program** and **Show in Folder**
(nothing is played inside the application). Videos are large: the project setting `MaxVideoOrManualMegabytes` of the scraper
configuration (default 200, 0 means no limit) is the largest single file that is downloaded, and the progress and the report show their
bytes apart from the pictures. A slot with an output tag (`video`, `manual`) is exported to `media/video/` and `media/manual/` and listed in
the game list. See `Docs/Design/VideosAndManuals.md`.
## Importing a project of the old tools

**File > Import Legacy Project...** makes a new RetroManager project from the project files of the old BatoceraManager and RetroScraper
tools. Choose the `.batoceraproj` (required) and the `.scraperproj` (optional), a new or empty folder for the new project and its name.
The old files are only read; nothing else on the disk is looked at (no pictures, ROM folders, caches or network). The import runs under a
progress dialog and **Cancel** leaves no project folder behind. When it is done the new project is opened (it is already saved) and the
**Output** panel holds the report: what was read, converted and skipped for each kind of object, with the reason and the first examples.

What comes across: the sources, the systems and all their games (every property, the media paths, which source supplied which file), the
scraper configuration, the mixes with their layers, the scraped media of each game matched by ROM path (locked picks and local images
included), and the output folders as destinations. Shader configurations, disk-image destinations and games of systems that are not in the
system table are reported and skipped. The scrape cache folder is carried over as written: check it. See `Docs/Design/LegacyImport.md` for
the full mapping. The first run on a real project is the real check: the format was written down from the old tools' code, not from a
trial.

## Help and licences

**Help > RetroManager Help** shows the help pages (`App/Assets/Help`, Markdown) in a window with links and Back. **Help > About** shows the version, the
licence line and a **Licence Notices** button that opens `THIRD-PARTY-NOTICES.md`.

## Packaging

`Tools\Package.ps1` builds Win64-Release, runs the tests (unless `-SkipTests`) and assembles `Build\Package\RetroManager-<version>\` (with `-Zip`
also a zip): the program, the assets and help pages (the program reads the `Assets` and `App\Assets` folders beside it first, and the source tree it was built from only when they are missing), `LICENSE`, `THIRD-PARTY-NOTICES.md`, `README.md` and the licence texts of the third-party
components in `Licenses\`. It prints the files with their sizes. **If the git-ignored developer credentials header exists, the Release program in
the package has your ScreenScraper developer credentials compiled in**; the script prints a warning. That is what a release you publish yourself
is meant to carry; build one on purpose, and remove the header first for a package that must not carry them.

## Layout

| Path | Content |
|---|---|
| `App/Src/Data` | Project data classes |
| `App/Src/Systems` | System table (`App/Assets/Data/Systems.json`) |
| `App/Src/Sources`, `App/Src/GameLists`, `App/Src/Hashing`, `App/Src/Import` | Folders and disk images, game lists, ROM hashes, importing |
| `App/Src/Browser` | Image browser model |
| `App/Src/ImageTool` | RetroImageTool: the command line program for disk images |
| `App/Src/Identify`, `App/Src/GameNames`, `App/Src/Curation` | DAT identification, title matching, list filter and bulk commands |
| `App/Src/Export`, `App/Src/Bios` | Export plan, copy, manifest, game list merge; BIOS lists and arcade dependencies |
| `App/Src/Scraper` | Scrape cache, ScreenScraper client, LaunchBox index, the scrape engine; `App/Src/CacheDump` is its console program |
| `App/Src/Views`, `App/Src/RetroManager` | User interface and the program |
| `App/Assets` | Icons and data files the application needs |
| `App/Tests` | Tests, test data, the performance measurement program |
| `Docs` | Design documents, plans, task documents |
| `Tools` | Build, check and package scripts |

## Licence

MIT, see `LICENSE`; the third-party components and their licences are in `THIRD-PARTY-NOTICES.md`. No games, ROMs, BIOS files or game media are part of this repository.
