# Commands, jobs and the image browser

How the import and hash services and the image browser reach the user. The services themselves are in `Import.md`; the readers are in
`Sources.md`. Code: `App/Src/Browser` (UI-free, in `RetroManagerCore`), `App/Src/Views/Jobs`, `App/Src/Views/ImageBrowser`,
`RetroServiceCommands`, `RetroCommandRegistration` (in `RetroManagerUi`).

## Commands

| Command id | Where | Scope |
|---|---|---|
| `Retro.ImportData` | Collection menu | every system of the project |
| `Retro.ImportNewGames` | context menu of a system | that system |
| `Retro.PruneMissingGames` | context menu of a system | that system; asks first |
| `Retro.UpdateMetadata` | Collection menu; context menu of a system or game | the selected games, else the selected systems, else everything |
| `Retro.ImportGameIds` | Collection menu | every system |
| `Retro.HashGames` | Collection menu; context menu of a system | the selected systems (or those of the selected games), else everything |
| `Retro.BrowseImage` | Collection menu; context menu of an image source | the selected image source |

There are no default shortcuts. A context-menu command acts on one selected item (the library's hook offers no more); several selected
games are handled by the Collection menu command.

Prune Missing Games only switches `IsIncluded` off; it deletes nothing and one undo restores it. Import Data has no confirmation, as in
the old tool.

## Jobs

`RetroJobController` runs one import or hash job at a time. `ImportJob` and `HashGamesJob` wrap `ImportRunner` and `HashGamesRunner`:
the label and progress show in the status bar, Cancel is there too, and the summary goes to the Output panel (problems as warnings).
While a job runs the six service commands and the browser's search and export are disabled.

- A cancelled import leaves the project unchanged: the runner undoes a half-applied transaction.
- When the project is closed or replaced during a job, the controller abandons the job at `DocumentClosing`.
- Known limit: during the apply phase of an import (slices on the main loop inside one open transaction) an edit or an undo by the
  user fails inside the library; the failure is caught and logged and the import continues. The library has no switch that makes
  the editor read-only for that time. Reading and planning allow editing.

## Image browser

One closeable dock panel per image source (`Image: <name>`, id `ImageBrowser.<source id>`), opened as a tab beside Properties. Browse
Image on the same source shows the existing panel. The panel is removed when the project closes. An image that cannot be opened shows
the error in the panel and in the log.

- **Partition bar**: one segment per GPT partition (name, type, size) with a minimum width; the share partition is highlighted.
  An info line gives the file name, size, disk GUID and whether the primary or the backup header was used.
- **Tree**: lazy. A folder is listed on a worker when it is expanded; folders first, then names without regard to case; size and
  modified columns.
- **Search**: the first search builds a `MemFileTree` of the whole share on a worker (a status-bar job with progress and cancel).
  Later searches filter that tree on the main thread: ASCII case-insensitive substring over names, at most 2000 hits shown.
- **Preview**: pictures (png, jpg, jpeg, bmp, gif, tga) are decoded on a worker, refused above 32 MiB or 16 million pixels and
  reduced to fit 1024 pixels. Text files show their first 4 KB. Anything else shows name, size, date and link details. A result
  that arrives after the selection moved on is dropped.
- **Export File**: writes `<name>.part` and renames it when complete; a failure or cancel removes the part file.
- **Export Directory**: creates `<chosen folder>/<directory name>` and copies recursively. A link to a file is exported as the
  content it points at. Links to folders, broken links, special files and names that Windows cannot hold are skipped and listed.
- The destination of an export may not lie inside the root of a folder source of the project. An image is never written.

## Tests

`App/Tests/BrowserTests.cpp` (core), `App/Tests/Ui/RetroServiceCommandsTests.cpp`, `App/Tests/Ui/RetroImageBrowserTests.cpp`. All data
is made up in temporary folders. The headless recordings do not include the panel, because it settles on worker threads.
`RetroScreenshotTests.cpp` writes `browser.bmp` and `imported.bmp` when the environment variable `RETRO_SHOT_DIR` names a folder, and
is skipped otherwise.
