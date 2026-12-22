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

## Run

```
Build\Win64-Debug\Bin\RetroManager.exe [project folder]
```

A project is a folder: one `<name>.gddata.json` file plus one file per system under `Systems/` and `Scraped/`.
`File > New` starts an empty project; `Collection > Add Systems...` adds systems from the built-in system table.
A small made-up project for trying things out is in `App/Tests/Data/SmallProject` (copy it first: saving writes
into the folder that is open).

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
