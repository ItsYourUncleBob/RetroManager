# Curation: game names and Filter By List File

Code: `App/Src/GameNames` (title matching and the LaunchBox name index) and `App/Src/Curation` (list files and the filter), both UI-free in
`RetroManagerCore`; the command, job, dialogs and the option are in `App/Src/Views` (`RetroServiceCommands`, `Jobs/ListFilterJob`,
`RetroListFilterResultDialog`, `RetroOptions`). Tests: `GameTitleMatcherTests`, `LaunchBoxIndexTests`, `ListFileReaderTests`,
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
