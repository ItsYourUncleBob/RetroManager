# Sources whose games arrive not included

Approved by the user on 2027-01-01. Background: `Docs/PlanningDocs/CollectionAsSource.md`, 8.8; plan decision D33.

## Goal

ROM hacks and homebrew lie in their own folder trees beside the collection. Such a tree is added to a project as a second source. Its games
must appear in the same systems but switched off, so that the user ticks the few they want, and nothing that works on the normal games
may pick or change them by accident.

## Plan

1. **The setting.** `RetroFilesSource` gets `bool NewGamesNotIncluded`, default false, group Usage, with a tooltip. Like its siblings it goes
   through `ImportSourceInfo` and `ImportSnapshotBuilder`.
2. **Creating.** `ImportGameCreate` gets `bool isIncluded = true`; the planner sets it to false for a game that such a source supplies;
   `ImportApplier::ApplyCreate` uses it. Import Data and Import New Games alike. A game that is already in the project keeps its `IsIncluded`.
3. **Matching.** The games of such a source are additions, never other copies of the normal games: its entries match games of the project, and
   games other sources supplied in this import, **by ROM path only** (not by id, hash or name). Otherwise a hack named like its original would
   be swallowed. The same holds the other way: a normal source must not match a game such a source supplied by anything but the ROM path.
4. **Filter By List File** leaves the games of such sources alone: they are no candidates, and are neither excluded nor given an `OurRanking`.
   The result dialog and the Output line say how many were left alone (only when there are any). "Of such a source" = the game's
   `SourceForRom` refers to a source of the project that has the setting on.
5. **Seeing them.** The Games tab gets a column "Source" with the name of the source in `SourceForRom` (empty when there is none), sortable
   like the others. Clicking the header brings the games of one source together.
6. The import summary says how many of the added games were added not included.
7. Tests for each point, among them: a hack with the name, hash or id of an included game; the source at a higher and at a lower priority;
   a second identical import makes no undo step; a game the user ticked stays ticked after Import Data, after the filter and after Prune;
   save and load; Undo. `RetroClassTests` for the property.
8. Design documents: `Import.md`, `Curation.md`, `ProjectData.md`; `README.md` where sources and the Games tab are described.

Not part of this: bulk commands (Include All and so on) keep working on everything selected.

## Status

- [x] Setting, creating, matching, summary
- [x] List filter
- [x] Games tab column
- [x] Tests in Debug and Release, headless check
- [x] Design documents, README
- [x] Reviewed

## Notes / Open questions

- Settled by the orchestrator from the approved description: points 3 and 4. Without them hacks with their original's name would be lost on
  import, or chosen by a best-games list instead of the original.
- Added while implementing, for review (`Import.md`, "Sources of extra games"): a missing game is excluded only when a source of its
  kind (with or without the setting) has its system. Without this, an unreachable collection would lose its games' ticks because a hacks
  folder has the same system, and the other way round.
- By the plan as written: an extra source placed above the collection takes over a game with the same ROM path; a hack whose file is
  renamed is a new game (not included) and the old one is excluded.
- Reviewed by the orchestrator on 2027-01-01; the rule "exclude a missing game only when a source of its own kind has the system" is accepted.

## Outcome

Done and verified on 2027-01-01; closed by the user the same day.

- `NewGamesNotIncluded` on a source brings its games in switched off, matched by ROM path only and left alone by Filter By List File. The Games
  tab has a Source column. See `Docs/Design/Import.md` and `Docs/Design/Curation.md`.
- Debug and Release tests (986 and 238 cases) and the headless check passed. Not yet tried in the real window or with real hack folders.
- Follows separately: the export also reads FBNeo's own list, for hacks that MAME's list does not know.
