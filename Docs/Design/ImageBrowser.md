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

`RetroJobController` runs one import or hash job at a time. `ImportJob` and `HashGamesJob` wrap `ImportRunner` and `HashGamesRunner`
and run under the library's modal progress dialog (`GDEProgressDialog`): the command is the title ("Import Data", "Compute Hashes
(snes)"), the status line is the phase ("Reading snes in Share Folder"), the bar follows the progress and there is a Cancel button
(Escape and the title-bar close cancel as well). The summary goes to the Output panel (problems as warnings). While the dialog is open
the main window gets no input at all: no editing, Undo, Save, closing the project, menu or shortcut; the window's own close button is
ignored until the job is over. The six service commands are disabled while a job runs.

- A cancelled import leaves the project unchanged: the runner undoes a half-applied transaction.
- When the project is closed or replaced during a job, the controller abandons the job at `DocumentClosing`.
- Edits during the apply phase (slices on the main loop inside one open transaction) cannot happen any more: the modal dialog blocks
  every way to edit, undo or save while the job runs, so the former "an edit or undo fails inside the library and is logged" limit is
  gone. The job is also still abandoned by code that closes the document (the dialog then closes with the job).
- The exports of the image browser run under the same dialog ("Export File", "Export Folder", with Cancel). The search index does not:
  it starts by itself when the user types in the search field, so a modal dialog would swallow the typing; it keeps its status-bar job
  and the tree shows a message while it is read. Listing a folder and the preview are short and stay non-modal too.

## Image browser

One closeable dock panel per image source (`Image: <name>`, id `ImageBrowser.<source id>`), opened as a tab beside Properties. Browse
Image on the same source shows the existing panel. The panel is removed when the project closes. An image that cannot be opened shows
the error in the panel and in the log.

- **Partition bar**: one segment per GPT partition (name, type, size) with a minimum width; the share partition is highlighted.
  An info line gives the file name, size, disk GUID and whether the primary or the backup header was used.
- **Tree**: lazy. A folder is listed on a worker when it is expanded; folders first, then names without regard to case; size and
  modified columns.
- **Search**: the first search builds a `MemFileTree` of the whole share on a worker (a status-bar job with progress and cancel; not modal).
  Later searches filter that tree on the main thread: ASCII case-insensitive substring over names, at most 2000 hits shown.
- **Preview**: pictures (png, jpg, jpeg, bmp, gif, tga) are decoded on a worker, refused above 32 MiB or 16 million pixels and
  reduced to fit 1024 pixels. Text files show their first 4 KB. Anything else shows name, size, date and link details. A result
  that arrives after the selection moved on is dropped.
- **Export File** (modal progress dialog with Cancel): writes `<name>.part` and renames it when complete; a failure or cancel removes the part file.
- **Export Directory** (the same dialog): creates `<chosen folder>/<directory name>` and copies recursively. A link to a file is exported as the
  content it points at. Links to folders, broken links, special files and names that Windows cannot hold are skipped and listed.
- The destination of an export may not lie inside the root of a folder source of the project. An image is never written.

## Use on real data

The user browsed a real 256 GB Batocera image on 2026-12-24; the panel responded in under a second. Export from a real image has not
been reported yet.

## Tests

`App/Tests/BrowserTests.cpp` (core), `App/Tests/Ui/RetroServiceCommandsTests.cpp`, `App/Tests/Ui/RetroImageBrowserTests.cpp`. All data
is made up in temporary folders. The headless recordings do not include the panel, because it settles on worker threads.
`RetroScreenshotTests.cpp` writes `browser.bmp` and `imported.bmp` when the environment variable `RETRO_SHOT_DIR` names a folder, and
is skipped otherwise.
