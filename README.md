# RetroManager

A manager for games and game media for EmulationStation based systems: Batocera, Knulli, RetroBat and Recalbox.
It builds curated collections from large ROM sets: import the games, pick the ones worth keeping, scrape and
compose their media, and export the result in place to a local folder or to a device's share.

The project is in development. What exists today is the application shell and the complete project data model
(systems, games, scraper configuration, scraped data, mixes, destinations); importing, scraping and exporting are
the stages that follow. The plan is in `Docs/PlanningDocs/RetroManagerPlan.md`.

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
X and shows the number of included games beside each system and Games).

Importing: select the `Games Config` item and add sources (a folder with ROMs, game lists and media, or a disk image file
of a Batocera share) in the project tree. Mark what each source supplies (ROMs, metadata, BIOS) in its properties, then
`Collection > Import Data` (or `Import New Games`, `Prune Missing Games`, `Update Metadata` in the context menu of a system). A progress
dialog with a Cancel button locks the window while it runs; the summary is in the Output panel; one Undo takes the whole import back.
`Collection > Compute Hashes` fills CRC-32, MD5 and SHA-1. `Collection > Identify Games` (or the context menu of a system) names the games from your DAT
files (No-Intro, Redump, MAME; or a libretro-database folder), found by those hashes: put the DAT files or folders in `DatPaths` and the libretro
folder in `LibretroDatabasePath` of the Games Config first. It sets `IdentifiedName`, `IdentifiedBy` and `DumpStatus`, and replaces a name that is still the file
name; nothing is bundled and nothing goes online (`Docs/Design/Identification.md`). `Collection > Filter By List File...` (or the context menu of a system) keeps the games that a list of top games names, in the list's order (one title per
line, `#` comments, `:` between aliases): the others are excluded, `OurRanking` is set, and a dialog shows the unmatched entries and the matches that
scored low. Set the folder of your lists in `Tools > Options...` (page Retro Manager, `TopListsFolder`); one `Edit > Undo` takes the filter back
(`Docs/Design/Curation.md`). `Collection > Browse Image...` (or right-click an image source) opens the
image: partitions, files, search, preview, and Export File... / Export Directory... to a folder outside the project's folder sources.

Curating: select systems (or games, or the `Systems` item) in the project tree, then `Collection > Curation`: Include All, Exclude All, Exclude Low Rated,
Order Alphabetically, Order By Ranking, Clear / Copy Favorites and Clear / Copy Kid Games (the first five are in the context menu of a system too). They need a
selection, each is one `Edit > Undo` step, and each writes a line per system to the Output panel ("snes: 412 excluded, 316 kept"). Exclude Low Rated reads its
threshold, keep list of companies and the unrated switch from `Tools > Options...` (page Retro Manager). The **Games** tab next to Table, History and Output lists the
games of the selected system with the columns Name, Included, Ranking, Rating, Dump, Region and ROM: click a header to sort (the project is not changed), and
Space, Return on the Included cell or the context menu toggles Included on the selected rows (`Docs/Design/Curation.md`).
A small made-up project for trying things out is in `App/Tests/Data/SmallProject` (`Small.rmproj`). The tests compare
that folder byte for byte, and saving writes into the folder that is open, so never save into it: copy it somewhere
else first. A project that names real images or ROM folders belongs outside the repository, or in `LocalTestData/`,
which git ignores.

## Layout

| Path | Content |
|---|---|
| `App/Src/Data` | Project data classes |
| `App/Src/Systems` | System table (`App/Assets/Data/Systems.json`) |
| `App/Src/Views`, `App/Src/RetroManager` | User interface and the program |
| `App/Assets` | Icons and data files the application needs |
| `App/Tests` | Tests, test data, the performance measurement program |
| `Docs` | Design documents, plans, task documents |
| `Tools` | Build and check scripts |

## Licence

MIT, see `LICENSE`. No games, ROMs, BIOS files or game media are part of this repository.
