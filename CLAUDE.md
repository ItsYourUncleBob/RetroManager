# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project Overview

**RetroManager** is a manager for games and game media for Batocera, Knulli, RetroBat and Recalbox systems.

This project contains a single application, RetroManager, and possibly test applications.

The intent is to one day make this project public and release it under the **MIT license**. Everything added to
the repository, including code, assets and documentation, must be suitable for that. The license text is in
`/LICENSE`; all projects in this GitHub account use the same license.

The plan is `Docs/PlanningDocs/RetroManagerPlan.md` (stages, decisions, data model), with the facts about the
code it is built from in `Docs/PlanningDocs/SourceSurvey.md`. The plan is a reference: progress is tracked in task
documents, never in the plan. Planning documents go in `Docs/PlanningDocs/` and design documents in
`Docs/Design/`; once written, treat the design docs as the source of truth over this summary, and update this
file with the decisions that affect how code is written.

## Two repositories

RetroManager is built on **GenericDataEditor**, the generic data-editing library and UI toolkit (C++23, SDL3).
It is a **sibling repository** (`../GenericDataEditor`) with its own git history, its own GitHub project and its
own `CLAUDE.md`, which applies to everything inside that folder. It is referred to by relative path only; never
write an absolute path to either repository in a tracked file.

- **All work is driven from this folder (`RetroManager`).** Sessions start here even when the work is in
  GenericDataEditor.
- A change is made, documented and tracked (task document, design document) in the repository whose files it
  changes.
- **Whenever a data-editor feature is added, first decide where it belongs:** is it specific to RetroManager, or
  does it (or a base class of it) belong in GenericDataEditor? Anything a different data-editing application
  could use (widgets, panels, model and serialization features, image, job, network or file utilities) goes in
  GenericDataEditor, with tests there; RetroManager keeps only what knows about games, systems, scraping or
  export. When a feature is partly both, put the general base class in GenericDataEditor and derive from it here.
- GenericDataEditor must never depend on, name or assume RetroManager.

## Repository Layout

| Path | Purpose | Version control |
|---|---|---|
| `App/Src/Data/` | Project data classes (`Games/`, `Scraper/`, `Mix/`, `Destinations/`), enums | git |
| `App/Src/Systems/` | System table and what works on it | git |
| `App/Src/Views/` | User interface: property widgets, dialogs, editor extensions | git |
| `App/Src/RetroManager/` | The program: `Main.cpp`, start-up | git |
| `App/Src/Scraper/` | Scrape cache, ScreenScraper client, LaunchBox index, scrape engine; `Media/` holds what the media views work on | git |
| `App/Src/Scraper/Pixelcade/` | Pixelcade marquee index, matcher and review list | git |
| `App/Src/Imaging/` | Mix layout, compositor and generated images | git |
| `App/Src/CacheDump/` | `CacheDump`, the console program that summarises and verifies a scrape cache | git |
| `App/Assets/` | Application assets: `Icons/`, `Data/Systems.json` | git |
| `App/Tests/` | doctest tests, `Support/` helpers, `Ui/` tests, `Perf/` measurement program, `Data/` made-up test projects, `Expected/` recorded UI output | git |
| `Tools/` | `Build.ps1`, `HeadlessCheck.ps1` | git |
| `Build/` | Build output per preset | **never versioned** |
| `Docs/Design/` | Design documents | git |
| `Docs/PlanningDocs/` | Planning documents | git |
| `Docs/Tasks/` | Task documents for work not yet complete | git |
| `Docs/CompletedTasks/` | Task documents moved here once done | git |
| `LocalFiles/` | Personal/local files (prompts) | **never versioned** |
| `LocalFiles/scratchpad/` | Scratch files of agents, and command files for the user | **never versioned** |
| `.claude/` | Shared Claude Code settings and commands | git (except `settings.local.json`) |

Empty folders hold a `.gitkeep` file so that git keeps them; delete it once the folder has real content.

## Build and Test

Windows x64, MSVC, CMake (3.28 or later) with Ninja, C++23. The library is compiled as part of this build from
`../GenericDataEditor` (override: `-LibraryRoot`, or the CMake variable `GENERIC_DATA_EDITOR_ROOT`); its SDL
sources are fetched once with `..\GenericDataEditor\Tools\FetchDependencies.ps1`.

```
Tools\Build.ps1 -Preset Win64-Debug -Test      # build and run all tests (also Win64-Release)
Tools\HeadlessCheck.ps1                        # compare the recorded main window; -WriteExpected records it
Build\Win64-Debug\Bin\RetroManager.exe [project folder]
```

- Visual Studio: open this folder with *File > Open > Folder*, choose `Win64-Debug`, start `RetroManager.exe`; the
  library's files are in the CMake Targets view.
- Targets: `RetroManagerCore` (static library, **no UI**: everything in `App/Src` except `Views/` and
  `RetroManager/`), `RetroManagerUi` (`App/Src/Views`), `RetroManager` (the program), `RetroManagerTests`,
  `RetroManagerUiTests` (a real editor on SDL's dummy video driver), `RetroManagerPerf` (measurement, not run by
  ctest), `CacheDump`. Source lists are globs: a new file under these folders is picked up at the next build.
- Logic that does not need a window (importing, matching, exporting, scraping, anything over the data) goes in
  `RetroManagerCore` with doctest tests; `Views` holds only widgets, dialogs and the glue to the editor.
- `App/Tests/Expected/` holds recorded UI text that is compared byte for byte. When a change alters it on
  purpose, record it again with `Tools\HeadlessCheck.ps1 -WriteExpected` and check that the differences are
  exactly the intended ones.
- Files are stored byte for byte (`.gitattributes`: `* -text`). New files use LF; keep the line endings of a file
  you edit.
- After a change to the data classes, run the tests in Debug and build Release (`/W4 /WX` in both).

## Code Conventions

The C++ conventions are those of `../GenericDataEditor/CLAUDE.md` ("C++ conventions"): PascalCase file names, one
class per file, PascalCase types and functions, `m_` / `s_` members, helpers as classes with static methods, no
lambdas or `std::function` as callbacks (signals with member slots, or plain function pointers),
`std::expected<T, Error>` for errors, `std::unique_ptr` ownership, UTF-8 `std::string`, model and UI on the main
thread. In addition, for this repository:

- The UI always shows the real class name wherever it names a type. There are no class display names; do not add
  one.
- Application code is in `namespace RetroManager`. Includes are relative to `App/Src`
  (`#include "Data/Games/RetroGame.h"`).
- **Data classes** are written with the library's `GD_*` macros (`Data/RetroDataBase.h` brings in the library
  names the macros need). Every property has a group and a tooltip; every class has an icon and its allowed
  children; a class without children is `GD_IS_LEAF`. The tests in `App/Tests/RetroClassTests.cpp` and
  `RetroRoundTripTests.cpp` check this for every class: add a new class to their tables.
- Changing data from code: on objects that are part of an open project, go through the document's commands or a
  transaction (one undo step per user action). The typed setters the macros generate (`SetX`, `XMutable`) are for
  building objects that are not in a project yet.
- **Enums stored in the scrape cache** (`GameImageMediaType`, `SystemImageMediaType`, `MediaSource`,
  `RegionEnum`) and the `CacheId` of a system in `Systems.json` are stored as integers in existing caches: only
  ever append, never reorder or renumber. Tests pin the values.
- A system is referred to by its system-table id (the roms folder name, such as `snes`), never by an index.
- The project containers that always exist (`GamesData`, `GamesConfig`, `RetroSystems`, `ScraperData`,
  `ScraperConfig`, `ScrapedData`, `MixData`, `MixMediaSources`, `Destinations`) are `GD_CLASS_FIXED`; code may
  rely on finding them.
- Test data is made up: fictional game names, placeholder paths such as `D:/Example/share`.
- `*.local.h` files (the developer credentials) are never committed. Tests use fake services and never the real
  Credential Manager entry.

Design documents: `Docs/Design/ProjectData.md` (data model, file layout, load and save measurements),
`Docs/Design/Scraping.md`, `Docs/Design/ScrapeCache.md`, `Docs/Design/ScreenScraper.md`,
`Docs/Design/LaunchBox.md`, `Docs/Design/ScraperViews.md`, `Docs/Design/Mixes.md`.

## Version Control

- The project is **git**, hosted on **GitHub** at `https://github.com/ItsYourUncleBob/RetroManager` (private for now).
- Ignore rules are in `/.gitignore`.
- **Agents may create, edit, delete and move project files, and stage those changes, without asking.**
  The user reviews the changes.
- **Do not commit or push without the user's explicit request.** The user's normal workflow is to review all
  changes before committing them themself.
- **Do not discard work that is not the agent's own, or rewrite history, without the user's explicit request.**
  This includes `git reset --hard`, `git checkout`/`git restore` over modified files, `git clean` and force-push.
- Never add build output or derived data.
- **The repository contains only code, documentation and the media the application needs to run** (icons, fonts
  and the like, in `App/Assets/`).
- Never add games, ROMs, BIOS files or game media (box art, videos, manuals) to the repository. Tests use small
  made-up sample files.

## Docs and Task Workflow

All documentation lives under `Docs/` in logical subfolders (Markdown).

### Task documents

- **When the user asks for task documents, create them in `Docs/Tasks/`.** Also create one for any non-trivial
  work that does not have one yet.
- **File naming:** `YYYY-MM-DD-short-name.md`, where the date is the day the task was started and the name is
  lowercase words joined by hyphens. Example: `Docs/Tasks/2026-12-21-initial-project-setup.md`.
- Each task document contains:
  - **Goal** - what and why
  - **Plan** - steps, files/classes affected
  - **Status** - checklist, updated as work progresses
  - **Notes / Open questions** - decisions made, things needing user input
- Keep the task document updated while implementing so work can be resumed in a later session.

### Completing tasks

- **When a task is complete (and the user agrees), move its document from `Docs/Tasks/` to
  `Docs/CompletedTasks/`** and add a short **Outcome** section. The file keeps its name.
- Use `git mv` for tracked files so that history follows the move.

Design decisions belong in `Docs/Design/`, not in task documents or code comments.

## General Guidelines for Claude

- This is a small team: favor clarity and fewer moving parts. Don't introduce frameworks, abstractions, or
  plugins without asking.
- Ask before making large structural decisions (language and framework, project module layout, data storage).
- **Third-party code and assets:** the project is to be released under the MIT license, so permissive licences
  only (MIT, BSD, zlib, Apache, public domain); nothing GPL, LGPL or MPL. Ask before adding a dependency.
  Check that the licence of a font, icon or other asset allows redistribution before adding it.
- **Tests:** every new feature gets a test. Build and run the tests before marking work done, in proportion to
  the change.
- The application manages people's game collections. Never run development or test code that writes to a real
  collection or device unless the user asks.
- **Scratch files go in `LocalFiles/scratchpad/`**, never in the session scratchpad or another temporary folder of the
  user profile, so that the user sees everything about this project in one place. This covers notes, trial scripts and
  their output, and the `.md` files with commands for the user to run. Create the folder if it is missing, use a
  subfolder per piece of work, and give the user the full path. It overrides any other scratchpad instruction. Pass the
  rule on to every subagent.
- Don't touch anything else under `LocalFiles/` unless asked.
