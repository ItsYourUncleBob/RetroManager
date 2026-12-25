# Curation: game names, Filter By List File, bulk commands and the games table

Code: `App/Src/GameNames` (title matching and the LaunchBox name index) and `App/Src/Curation` (list files and the filter), both UI-free in
`RetroManagerCore`; the command, job, dialogs and the option are in `App/Src/Views` (`RetroServiceCommands`, `Jobs/ListFilterJob`,
`RetroListFilterResultDialog`, `RetroOptions`); the bulk commands and the games table are described at the end of this document. Tests: `GameTitleMatcherTests`, `LaunchBoxIndexTests`, `ListFileReaderTests`,
`ListFilterPlannerTests`, `ListFilterServiceTests`, `Ui/RetroFilterByListFileTests`; measurement:
`RetroManagerSourcesPerf --phase filter`; optional real-data test in `RealProjectTests.cpp`. Plan decisions D20, D22 to D24.

## Title matching (`GameTitleMatcher`, `GameTitleKey`, `TitleText`)

`Score(a, b)` is a number from 0 to 1 for two titles. Anything at or above `MatchThreshold` (0.72) is a match; a match below
`LowConfidenceBelow` (0.90) is reported as low confidence. The rules, in order (each has a table test in `GameTitleMatcherTests`):

1. **Normalisation.** Accents are removed (Latin-1 Supplement and Latin Extended-A letters; combining marks dropped), letters are
   lower-cased, `&` becomes "and", apostrophes are removed, bracketed groups (`(USA)`, `[!]`, `{x}`) are removed, every other character
   that is not an ASCII letter or digit separates words.
2. **Numbers.** Roman numerals ii to xx and the words one to ten become digits ("Part II" = "Part 2"). `i`, `v` and `x` alone are left as
   they are. The sequence of numbers must be equal on both sides, otherwise the score is 0.
3. **Sequel markers** (the words that make a different game of the same series; the set is `GameTitleMatcher::IsSequelMarker`)
   must be equal on both sides, otherwise 0: a hard gate.
4. **Noise tokens** (region and revision words such as `usa`, `europe`, `rev`, `beta`, and articles; `IsNoiseToken`) do not count as
   identity but make the score 0.97 instead of 1.0 when they differ.
5. **Identical** identity tokens: 1.0; the same identity with different noise: 0.97.
6. **Articles.** A trailing ", The" (and the like) is moved: "Legend, The" equals "The Legend".
7. **Alternates.** A title with ` / ` or ` | ` is several titles; the best pair scores.
8. **Subtitles.** The text after the first spaced `:`, `-`, en dash, em dash or `~` is a subtitle. The main titles must be equal (else 0).
   If only one side has a subtitle: 0.90. If both have one: the overlap of their non-noise words gives
   `0.72 + 0.20 * 2 * shared / (words A + words B)`; no shared word gives 0.

**Unicode.** Titles are UTF-8. Only the Latin accents above are folded; other non-ASCII letters (Greek, Cyrillic, kana, ligatures such as
`ae` and `ss` letters, `o` with stroke) act as word separators, so a title written wholly in them has no words and matches nothing (not
even itself). The Qt original used NFKD with the same practical effect.

## The LaunchBox name index (optional)

`LaunchBoxNameIndex` maps (platform, normalised title) to LaunchBox database ids, from `Metadata.xml` (games and alternate names) and
`Files.xml` (arcade ROM file names) in `{ScrapeCacheRoot}/LaunchBox`. The platform names come from `LaunchBoxNames` of the system in
`Systems.json`. `LaunchBoxRecordReader` streams the file (no DOM); `LaunchBoxIndexBuilder` builds the index; `LaunchBoxIndexStore` keeps the
last one for the session (key: folder, size and time of the two files). A game name beats an alternate name; keys of fewer than 4
characters, with more than 3 ids, or made only of noise words are dropped. The index is **optional**: without it the filter works by
title scores only, which is what the tests use by default.

No disk cache. Measured on the real 499 MB `Metadata.xml` and 14 MB `Files.xml` (Release): 183,052 games, 231,427 name keys, 9,763 arcade
files, **built in 4.4 s**, peak working set 119 MB. The old tool's binary cache was written because its Qt parse was slower; 4.4 s once per
session, under the progress dialog, does not justify a cache file format that has to be versioned.

## List file (`ListFileReader`)

One title per line. UTF-8 with or without a byte order mark, UTF-16 with a byte order mark, and a file that is not valid UTF-8 is read as
Windows-1252; LF or CRLF. Empty lines and lines starting with `#` are ignored. A line may hold aliases separated by `:` (`Title:Other
Title`), so a title cannot contain a colon; aliases are trimmed. **Line order is rank.** A line that repeats an earlier line (same aliases,
ignoring case) is dropped and counted; the old tool kept it. `TopListLocator` finds `<system id>.txt` (case-insensitive), else
`<display name>.txt`, in the top-lists folder.

## The filter (`ListFilterPlanner`, `ListFilterApplier`, `ListFilterRunner`)

1. **Snapshot** (main thread): the system's games (name, ROM path, identified name, region, `IsIncluded`, `OurRanking`), `MaxGamesToKeep`,
   `RegionPriority`, the LaunchBox folder.
2. **Plan** (worker): each game is a candidate under its name, its ROM file's base name (when different), its identified name and its
   LaunchBox alternate names. An inverted index by word keeps candidate lookup fast. A pair is accepted when the list entry and the game
   share a LaunchBox id (score 1.0) or score at least 0.72. Pairs are sorted best score first and assigned greedily: one game per entry and
   one entry per game.
3. **Variants.** When several ROMs of one title match an entry equally, one is chosen: by the project's `RegionPriority` (the region
   code in the game's `Region` property or in the name's tags), then non-pre-release (beta, proto, demo, sample) before pre-release, then
   system order. The others are not included. (The old tool took the lowest candidate index.)
4. **Rank** is the position among the *matched* entries in list order, from 0. `MaxGamesToKeep` > 0 keeps ranks below it; matched games
   beyond it are excluded but keep their `OurRanking`. Unmatched games get `OurRanking` -1 and are excluded.
5. **Apply** (main thread, slices of a time budget): one transaction, `GDSetPropertyCommand` for `IsIncluded` and `OurRanking` of each game
   whose value changes only, so a repeat run plans nothing. One Undo reverts the whole filter. A game that changed since the snapshot is
   skipped and counted. Cancelling during the apply aborts the transaction.

A game that the list names becomes included even when it was excluded before (for example by Prune Missing Games): the filter sets the
whole system. Open question for the user whether a Prune-excluded game should stay excluded.

## Command, option and dialogs

`Retro.FilterByListFile` "Filter By List File..." is in the Collection menu and the context menu of a system. It opens a file dialog
starting on the system's list in the top-lists folder when there is one, else on that folder, else on the project's folder; then the job
runs under the modal progress dialog; then `RetroListFilterResultDialog` shows the counts (games included and excluded, matches by LaunchBox
id and by title, the MaxGamesToKeep cut), the unmatched list entries, and the low-confidence matches (list title, game, score), and says that
Undo reverts the filter. The only button is Close.

The top-lists folder is the application option `TopListsFolder` of the page "Retro Manager" of the Options dialog (`RetroOptions`, a
`GDEOptionsObject` registered with `GDEEditorApplication::AddOptionsPage`); it is kept in the user settings, never in a project.

## Measurements (Release, generated made-up data, title scores only)

| Case | Plan | Longest main-thread stall | Undo |
|---|---|---|---|
| 5,000 games, 500-line list | 0.058 s | 9 ms | 5 ms |
| 50,000 games in 25 systems, one system at a time, 500-line list each | 27 ms on average per system (28 ms slowest) | 5 ms | 2 ms |

A repeat run plans nothing and adds no undo step (23 to 43 ms). Peak working set for the 50,000-game case: 135 MB.

Real collection (snes and nes, in-memory trial, counts only): see the task document.

## Differences from the old tool

- Undoable (the old filter used property writes without undo).
- A result dialog instead of a log line; unmatched and low-confidence entries are listed.
- Duplicate list lines are dropped; region choice for variants; aliases are trimmed.
- No binary index cache; the index is built from the XML in 4.4 s and kept for the session.


# Bulk commands (stage 4, step 4)

Code: `App/Src/Curation/Bulk*` and the library's `GDReorderChildrenCommand` (UI-free, in `RetroManagerCore`); `Views/RetroBulkCommands`, `Views/Jobs/BulkJob`,
`RetroOptions` (the user interface). Tests: `BulkCommandTests`, `Ui/RetroBulkCommandsTests`; measurement: `RetroManagerSourcesPerf --phase bulk` and the
`[perf]` case of `Ui/RetroGamesTablePerfTests` (environment `RETRO_PERF`).

## What they do (ported from `BatoceraManager.cpp`)

Pipeline as for the filter: `BulkPlanner` reads the document once and plans (only the games that change, so a repeat plans nothing and adds no undo
step); `BulkApplier` applies it on the main thread through the document's commands inside ONE `GDTransaction` (`GDSetPropertyCommand` per changed game,
one `GDReorderChildrenCommand` per reordered system), in slices; `BulkRunner` posts the slices on the main-thread queue (the job's engine), `BulkService`
runs it in one call (tests, small plans). A game or system that is gone when the plan is applied is skipped with a note.

| Command | Old tool (what it did) | Here |
|---|---|---|
| Include All / Exclude All | `IsIncluded` of the games below the selected items; the system's own `IsIncluded` untouched; used a macro | The same, undoable. A selected game works on that game alone; a selected container (`Systems`) takes the systems below it. |
| Exclude Low Rated ("Delete Low Ranked") | `Rating < 0.4` and no company of a fixed list (`Nintendo, Sega, Namco, Capcom, Atari, SNK, Taito, Data East`) as a case-insensitive **substring** of developer or publisher; **a game with Rating 0 (unrated) is excluded** (0 < 0.4) | The same rule; the threshold and the list are options (below). **Difference: an unrated game (Rating 0) is kept** unless the option `ExcludeUnrated` is on. Only games that are included are looked at. Empty entries in the keep list match nothing. |
| Order Alphabetically | Case-insensitive compare of the names (Qt), ties by the exact text; the order written without undo | Names lower-cased with the library's `ToLowerUnicode`, compared by code unit; ties by the exact text ("Apple" before "apple"). Children that are not games keep their places. Undoable. The matcher's normalised key is not used: the old tool did not. |
| Order By Ranking | `OurRanking` ascending, `-1` after the ranked ones, ties alphabetical; **nothing is done (and a warning logged) when no game of the system is ranked** | The same, undoable; the "no game has a ranking" line is in the system's summary line. |
| Clear Favorites / Clear Kid Games | `MakeFavorite` / `MakeKidGame` off for the selected games (the device's `IsFavorite` / `IsKidGame` untouched); the favourites commands without undo, the kid-game ones in one macro | The same, undoable (one step). |
| Copy Favorites / Copy Kid Games | `MakeFavorite = IsFavorite`, `MakeKidGame = IsKidGame` for **every** selected game, in both directions: a game that is not a favourite on the device **loses** its `MakeFavorite` | The same. |
| Update Counts | Recomputed the included counts by hand | **Not needed**: the counts are live (`RetroIncludedGamesCache` forgets its number on every `IsIncluded` change, addition and removal, and every command, undo and redo goes through the document; tested after each command and after undo and redo). |

**Where they act.** The old tool acted on the tree selection and so do these; every one of them needs a selection (nothing is done to "everything" by
accident). Scope: the games of the selected systems, the selected games themselves (property commands; the two ordering commands take the systems of the
selected games), the systems below a selected container such as `Systems`. A game named together with its whole system counts once. A selection of anything
else (the Games Config, an empty selection) disables the commands. They are also disabled while a job runs or no project is open.

**Menus.** Collection menu > **Curation** submenu holds all nine; the context menu of a system has Include All, Exclude All, Exclude Low Rated, Order
Alphabetically and Order By Ranking (the library's context entries are offered for one selected item, and a submenu is not possible there). No default chords.
A one-line summary per system goes to the Output panel ("snes: 412 excluded, 316 kept"; "snes: 2 included, 1 already included"; "snes: 2 cleared, 1 not set";
"snes: 2 changed, 1 already equal"; "snes: 5000 games ordered" or "already in order"), then a total ("Exclude All: 412 of 728 games changed"), which is also the
status bar message. Systems beyond 40 lines are counted ("... and N more systems"). A keep-list company that spared a low-rated game is counted in the line.

**Options** (page "Retro Manager" of `Tools > Options...`, `RetroOptions`, kept in the user settings): `LowRatedBelow` (0.4), `KeepCompanies` (list; default the old
list), `ExcludeUnrated` (off). `BulkOptions` is the copy the planner takes, so the core has no editor dependency. A stored empty list stays empty (tested).

## Reordering 5,000 games: `GDReorderChildrenCommand` (library)

`GDMoveCommand` snapshots the `ChildOrderVal` of **all** siblings at every move (`GDChildOrderSnapshot::Capture`), so ordering n games with it is n snapshots of n
entries (quadratic) and one `ChildrenReordered` per move, each rebuilding the tree's child list and resetting it. Measured (`--phase bulk --games 5000 --systems 1`, a 5,000-game system put in
reverse name order with one `GDMoveCommand` per game in one transaction, no editor attached): 4,996 moves, **1.10 s, peak working set 25 MB to 428 MB**, undo 0.74 s; a single reorder command does
the same in 7 ms with no growth. The command was first written here and now lives in GenericDataEditor as `GDReorderChildrenCommand::Create(parent, order, text)` (design: `Docs/Design/GenericDataFramework.md`
in that repository): it writes each changed child's `ChildOrderVal` once through `SetProperty` (so the change signals and dirty marks are the normal ones), sorts the children, sets the
children-changed flag and emits `ChildrenReordered` once; Undo restores the recorded orders (one snapshot) and sorts again. `BulkApplier` uses it.

## Measurements (Release, generated made-up data, title scores only)

| Case | Plan | Longest main-thread stall | Undo |
|---|---|---|---|
| 5,000 games, 500-line list | 0.058 s | 9 ms | 5 ms |
| 50,000 games in 25 systems, one system at a time, 500-line list each | 27 ms on average per system (28 ms slowest) | 5 ms | 2 ms |

A repeat run plans nothing and adds no undo step (23 to 43 ms). Peak working set for the 50,000-game case: 135 MB.

Real collection (snes and nes, in-memory trial, counts only): see the task document.

## Differences from the old tool

- Undoable (the old filter used property writes without undo).
- A result dialog instead of a log line; unmatched and low-confidence entries are listed.
- Duplicate list lines are dropped; region choice for variants; aliases are trimmed.
- No binary index cache; the index is built from the XML in 4.4 s and kept for the session.


# Bulk commands (stage 4, step 4)

Code: `App/Src/Curation/Bulk*` and the library's `GDReorderChildrenCommand` (UI-free, in `RetroManagerCore`); `Views/RetroBulkCommands`, `Views/Jobs/BulkJob`,
`RetroOptions` (the user interface). Tests: `BulkCommandTests`, `Ui/RetroBulkCommandsTests`; measurement: `RetroManagerSourcesPerf --phase bulk` and the
`[perf]` case of `Ui/RetroGamesTablePerfTests` (environment `RETRO_PERF`).

## What they do (ported from `BatoceraManager.cpp`)

Pipeline as for the filter: `BulkPlanner` reads the document once and plans (only the games that change, so a repeat plans nothing and adds no undo
step); `BulkApplier` applies it on the main thread through the document's commands inside ONE `GDTransaction` (`GDSetPropertyCommand` per changed game,
one `GDReorderChildrenCommand` per reordered system), in slices; `BulkRunner` posts the slices on the main-thread queue (the job's engine), `BulkService`
runs it in one call (tests, small plans). A game or system that is gone when the plan is applied is skipped with a note.

| Command | Old tool (what it did) | Here |
|---|---|---|
| Include All / Exclude All | `IsIncluded` of the games below the selected items; the system's own `IsIncluded` untouched; used a macro | The same, undoable. A selected game works on that game alone; a selected container (`Systems`) takes the systems below it. |
| Exclude Low Rated ("Delete Low Ranked") | `Rating < 0.4` and no company of a fixed list (`Nintendo, Sega, Namco, Capcom, Atari, SNK, Taito, Data East`) as a case-insensitive **substring** of developer or publisher; **a game with Rating 0 (unrated) is excluded** (0 < 0.4) | The same rule; the threshold and the list are options (below). **Difference: an unrated game (Rating 0) is kept** unless the option `ExcludeUnrated` is on. Only games that are included are looked at. Empty entries in the keep list match nothing. |
| Order Alphabetically | Case-insensitive compare of the names (Qt), ties by the exact text; the order written without undo | Names lower-cased with the library's `ToLowerUnicode`, compared by code unit; ties by the exact text ("Apple" before "apple"). Children that are not games keep their places. Undoable. The matcher's normalised key is not used: the old tool did not. |
| Order By Ranking | `OurRanking` ascending, `-1` after the ranked ones, ties alphabetical; **nothing is done (and a warning logged) when no game of the system is ranked** | The same, undoable; the "no game has a ranking" line is in the system's summary line. |
| Clear Favorites / Clear Kid Games | `MakeFavorite` / `MakeKidGame` off for the selected games (the device's `IsFavorite` / `IsKidGame` untouched); the favourites commands without undo, the kid-game ones in one macro | The same, undoable (one step). |
| Copy Favorites / Copy Kid Games | `MakeFavorite = IsFavorite`, `MakeKidGame = IsKidGame` for **every** selected game, in both directions: a game that is not a favourite on the device **loses** its `MakeFavorite` | The same. |
| Update Counts | Recomputed the included counts by hand | **Not needed**: the counts are live (`RetroIncludedGamesCache` forgets its number on every `IsIncluded` change, addition and removal, and every command, undo and redo goes through the document; tested after each command and after undo and redo). |

**Where they act.** The old tool acted on the tree selection and so do these; every one of them needs a selection (nothing is done to "everything" by
accident). Scope: the games of the selected systems, the selected games themselves (property commands; the two ordering commands take the systems of the
selected games), the systems below a selected container such as `Systems`. A game named together with its whole system counts once. A selection of anything
else (the Games Config, an empty selection) disables the commands. They are also disabled while a job runs or no project is open.

**Menus.** Collection menu > **Curation** submenu holds all nine; the context menu of a system has Include All, Exclude All, Exclude Low Rated, Order
Alphabetically and Order By Ranking (the library's context entries are offered for one selected item, and a submenu is not possible there). No default chords.
A one-line summary per system goes to the Output panel ("snes: 412 excluded, 316 kept"; "snes: 2 included, 1 already included"; "snes: 2 cleared, 1 not set";
"snes: 2 changed, 1 already equal"; "snes: 5000 games ordered" or "already in order"), then a total ("Exclude All: 412 of 728 games changed"), which is also the
status bar message. Systems beyond 40 lines are counted ("... and N more systems"). A keep-list company that spared a low-rated game is counted in the line.

**Options** (page "Retro Manager" of `Tools > Options...`, `RetroOptions`, kept in the user settings): `LowRatedBelow` (0.4), `KeepCompanies` (list; default the old
list), `ExcludeUnrated` (off). `BulkOptions` is the copy the planner takes, so the core has no editor dependency. A stored empty list stays empty (tested).

## Reordering 5,000 games: the library's move command is too expensive, so there is `ReorderChildrenCommand`

`GDMoveCommand` snapshots the `ChildOrderVal` of **all** siblings at every move (`GDChildOrderSnapshot::Capture`), so ordering n games with it is n snapshots of n
entries (quadratic) and one `ChildrenReordered` per move, each rebuilding the tree's child list and resetting it. Measured (`--phase bulk --games 5000 --systems 1`, a 5,000-game system put in
reverse name order with one `GDMoveCommand` per game in one transaction, no editor attached): 4,996 moves, **1.10 s, peak working set 25 MB to 428 MB**, undo 0.74 s; `ReorderChildrenCommand` does
the same in 7 ms with no growth, and with an editor attached the tree would rebuild its child list and reset 5,000 times on top.
`ReorderChildrenCommand` (RetroManager, a `GDCommand`) writes each child's `ChildOrderVal` once through `SetProperty` (so the change signals and dirty marks are the
normal ones), sorts the children (`SortChildrenByOrder`), sets the children-changed flag and emits `ChildrenReordered` once; Undo restores the recorded orders
(one snapshot, 5,000 entries) and sorts again. It reaches into the library through public API only. **Library hook that would replace it:** a
`GDReorderChildrenCommand(parent, newOrder)` in GenericDataEditor, or `GDItem::SetChildOrder(const std::vector<GDItem*>&)`.

## Measurements

Release, AMD Ryzen Threadripper 3970X, made-up data (`RetroManagerSourcesPerf --phase bulk`, no editor attached, one apply call; `slices` of 100 ms were never needed).

| Command | 5,000 games, 1 system: apply / undo | 50,000 games, 25 systems, all selected: plan / apply / undo |
|---|---|---|
| Exclude All (37,292 games change) | 8 ms / 4 ms (3,750 changes) | 5 ms / 71 ms / 42 ms |
| Include All (50,000) | 8 ms / 5 ms | 4 ms / 88 ms / 56 ms |
| Exclude Low Rated (17,700) | 3 ms / 2 ms | 15 ms / 31 ms / 20 ms |
| Order Alphabetically (25 systems) | 7 ms / 6 ms (plan 3 ms) | 30 ms / 76 ms / 64 ms |
| Order By Ranking | 7 ms / 6 ms (plan 2 ms) | 26 ms / 76 ms / 64 ms |
| Copy / Clear Favorites (10,000) | 2 ms / 1 ms | 4 ms / 20 ms / 11 ms |
| Copy / Clear Kid Games (7,150) | 1 ms / 1 ms | 4 ms / 14 ms / 8 ms |

A repeat of each plans nothing. Peak working set for the whole run of 18 commands and their undo and redo: 26 MB for 5,000 games, 157 MB for 50,000 (the project itself is
about 100 MB). The included count is rebuilt in under a millisecond after each.

**With the real editor listening** (`Ui/RetroGamesTablePerfTests`, [perf], 5,000 games in `snes`, Release, the project tree, both tables and the property panel attached; the same commands
through `RetroBulkCommands::Run`), the cost was 100 to 1,000 times the model's, and not in this code: every property write made the project tree do work proportional to the games it
showed (`GDETreeView` recomputed its content width over every visible row per change, `GDEProjectTreeModel::UpdateDirtyUp` scanned all siblings, the property panel re-read rows per change
over a big selection, an undo of a removal rebuilt the rows per removed node). The library now has the "views react once per frame" rule (`Docs/Design/GenericDataFramework.md`, GenericDataEditor);
nothing in RetroManager changed for it except using `GDReorderChildrenCommand`. Main-thread time of the command, and of the next frame:

| | before: tree expanded | before: collapsed | after: expanded (command / next frame) | after: collapsed |
|---|---|---|---|---|
| Exclude All (3,752 changes) / undo | 6.5 s / 6.3 s | 0.66 s / 0.65 s | 0.013 s / 0.035 s; undo 0.009 s / 0.035 s | 0.011 s / 0.031 s |
| Include All (1,250) | 2.1 s | 0.22 s | 0.005 s / 0.035 s | 0.004 s / 0.031 s |
| Exclude Low Rated (1,500) | 2.5 s | 0.27 s | 0.010 s / 0.035 s | 0.006 s / 0.031 s |
| Order Alphabetically / By Ranking (5,000 `ChildOrderVal` writes) | 8.6 s / 9.1 s | 0.90 s / 0.88 s | 0.022 s / 0.020 s, next frame 0.034 s | 0.017 s / 0.015 s |
| Exclude all 5,000 selected rows in the Games table | 11.7 s (undo 11.6 s) | (expanded) | 0.305 s (undo 0.305 s) | |

Still slow: selecting all 5,000 rows of the Games table takes 0.58 s (the selection is mirrored into the editor's selection and the property panel rebuilds for it). Looked at in step 5c: setting the
editor's selection to the 5,000 games costs 0.19 s on its own plus 0.12 s at the next frame; the rest is the table's side. No single cheap cause was found (the library's linear `RowOf` of its table model and
a linear de-duplication in the project tree's selection mirror were quadratic too and are fixed, but that did not move the number); not changed.

**Decision.** A plan of at most `RetroBulkCommands::DefaultSynchronousLimit` = 5,000 steps (100 until step 5c) is applied at once; anything bigger runs as a `BulkJob` under the modal progress
dialog (slices of 100 ms, so the window stays alive, Cancel undoes what was applied). Raised in step 5c because a step now costs the editor about 5 microseconds (every bulk command on 5,000 games takes
0.005 to 0.025 s, the project tree expanded or collapsed, Hide Excluded on or off), while the job path started with a main-thread pause of about 0.8 s, which is gone since step 5d (see "Measurements: Import Data" below); the limit is left at 5,000.

# The games table (stage 4, step 5)

Code: `Views/RetroGamesTableModel` and `Views/RetroGamesTablePanel`, installed by `RetroEditorExtensions` as the fixed dock panel **Games** (a tab next to Output, Table and History; it is added with `AddDynamicPanel(..., activate = false)`, so the Output tab stays in front at start-up; by default the layout makes a newly placed dynamic panel the active tab of its group).
Tests: `Ui/RetroGamesTablePanelTests`; screenshot case `[screenshot] the games table of a system`; measurement: the `[perf]` case.

**The library's Table panel was looked at first** (`GDETablePanel`, `GDEDataTableModel`): it already shows the children of the selected item, sorts by any column (stable, by the type's compare), keeps its
selection in step with the editor's, edits a cell through the property's compact widget (the very command of the property panel, so an `IsIncluded` toggle there is undoable and updates the tree), and
paints only the visible rows. What it cannot do is choose columns: a table shows **every** visible property of the class, 71 columns for a `RetroGame` (Name, Class, then every group of properties), and
the only way to hide one is `GD_ATTR_HIDDEN`, which hides it from the property panel too. So the Games panel is RetroManager's own widget on the library's `GDETableView`, with a model that has the
columns wanted. **Missing library hook:** a per-class table-column list (an attribute such as `GD_ATTR_TABLE_COLUMNS(RetroGame, Name, IsIncluded, ...)` read by `GDEDataTableModel`), after which this panel could go.
The library's Table panel stays as it is (it is the editor for everything else).

**Columns:** Name, Included (Yes / No), Ranking (`OurRanking`, blank when -1), Rating (blank when 0), Dump (`DumpStatus`), Region, ROM (`RomPath`). Rows of games that are not included are muted.

- **System:** the selected system, or the system of the selected game; any other selection leaves the table as it is; a closed project empties it. The label says "snes: 728 games" or "snes: 3 of 728 games" (search).
- **Sorting:** a header click sorts, again for descending. It is **view state**: the row list is sorted, the project's child order, the undo stack and the dirty flag are not touched. Names and text columns compare lower-cased;
  Ranking puts the unranked games last when ascending. A game that changes does not jump to another row until the next sort. The sort starts again when another system is shown.
- **Selection:** rows select the games in the editor's selection (the property panel follows, several games show "multiple values") and the other way round.
- **Included:** Space, Return or a double click on the Included cell, or the context menu (Include Selected, Exclude Selected). On a selected row it applies to all selected rows, always to the opposite of the
  row's present value, in ONE undo step ("Exclude Folder Quest", "Include 12 games"); on a row that is not selected, to that row. It is the property command, so the tree's X marks and the counts follow. Editing the other
  columns is left to the property panel (select the rows; several can be edited at once) and to the library's Table panel.
- **Search:** a field filters by name.
- **Rows follow the project:** added and removed games, undo, redo, bulk commands and reordering (unsorted rows follow the project's order). Many added games make the rows dirty once and the next paint collects them (an import
  of 5,000 games is one rebuild, not 5,000); a removed game's row goes at once, so no row ever points at a freed game.

## Measurements (Release, 5,000 games in one system, real editor)

| | Games panel | library Table panel (71 columns) |
|---|---|---|
| Show the system and draw the first frame | 64 ms | 63 ms |
| A frame with the table visible (average of 20) | < 1 ms | < 1 ms |
| Sort by a column and draw | 33 to 38 ms | 35 ms |
| Select all rows (the editor selection follows) | 0.66 s | |

Both panels paint only the visible rows, so scrolling costs nothing per frame; sorting 5,000 rows takes a few tens of milliseconds. The slow cases are those of the section above (changing thousands of games with the tree
expanded, or with thousands selected: Exclude Selected on 5,000 rows takes 11.7 s).

## Measurements: Import Data and Hide Excluded (step 5c, Release, 5,002 games in one system, real editor on the dummy driver)

`[perf]` case in `Ui/RetroImportPerfTests` (`RETRO_PERF=1`, `RETRO_PERF_GAMES`). Import Data runs its jobs with a frame per loop iteration; "stall" is the longest single iteration.
Before = library at `f588c93`, after = with the filtered-tree changes (library task `2026-12-25-bulk-change-cost`, step 5).

| Case | import before | import after | undo before / after | redo before / after |
|---|---|---|---|---|
| tree expanded, Hide Excluded off | 0.96 s (stall 0.78) | 0.98 s (0.80) | 0.048 / 0.050 s | 0.048 / 0.049 s |
| tree expanded, Hide Excluded on | 9.25 s (stall 0.83) | 0.95 s (0.78) | 6.6 / 0.049 s | 6.7 / 0.051 s |
| system collapsed, Hide Excluded off | 0.98 s (0.81) | 0.95 s (0.78) | 0.037 / 0.039 s | 0.044 / 0.046 s |

The stall of about 0.8 s at the start of every job (the same with the tree unfiltered or collapsed, and for a bulk command run as a job) was not the tree: it was creating the renderer of the modal
progress dialog's window, `SDL_CreateRenderer(window, nullptr)`, which on SDL's dummy video driver first tries a "gpu" renderer (0.77 s, fails) before the software one. Fixed in the library (task
`2026-12-25-bulk-change-cost`, step 6). Same case after the fix and after the library's step 7 (additions to one parent O(n)):

| Case | import before | import now | undo before / now | redo before / now |
|---|---|---|---|---|
| tree expanded, Hide Excluded off | 0.98 s (stall 0.80) | 0.17 s (0.11) | 0.050 / 0.032 s | 0.049 / 0.044 s |
| tree expanded, Hide Excluded on | 0.95 s (0.78) | 0.17 s (0.11) | 0.049 / 0.033 s | 0.051 / 0.047 s |
| system collapsed, Hide Excluded off | 0.95 s (0.78) | 0.17 s (0.11) | 0.039 / 0.031 s | 0.046 / 0.040 s |

On a real display each new window still pays for its Direct3D 11 device (about 0.19 s on the development machine; measured with a standalone SDL program, not with the application), so the progress
dialog opens with that pause there; the dummy driver is what the tests and measurements use.

Bulk commands with Hide Excluded on, tree expanded (same `[perf]` file): as a job (limit 100) Exclude All 0.89 s before and 0.86 s after (stall 0.78), undo 0.045 / 0.044 s; Include All 0.030 / 0.027 s, its undo
7.2 s before and 0.47 s after (still slow: 5,000 games leave the tree at once); all at once (limit 100,000) Exclude All 0.025 / 0.024 s, Include All 0.025 / 0.025 s.

## Differences from the old tool

- Every bulk command is undoable and one undo step (the old tool's favourites commands and its ordering were not undoable).
- An unrated game is kept by Exclude Low Rated by default.
- The threshold and the company list are options, not constants.
- No Update Counts (the counts are live).
- The favourite and kid-game commands, and Include / Exclude All, work on a selection of games as well as of systems.
- A table of the games of a system (the old tool had only the tree).
