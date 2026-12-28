# Stage 9: media in export

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 9 and sections 5.3 (media precedence), 5.4 and 7.3. Design it extends:
`Docs/Design/Export.md`, `Docs/Design/Mixes.md`. The old code it replaces: RetroScraper's `MediaPublisher` (survey 4.4).

## Goal

One export writes ROMs, BIOS, game lists and all media: the scraped pictures of the configured slots and the generated pictures of the
mixes are copied to the destination and named in `gamelist.xml`, beside (and before) the media the sources carry. From here the user
exports to real devices.

## Rules that stand

- A destination is a folder (D25). Development and test code writes only to temporary folders; a trial export of real data goes to the
  trial export folder under `LocalFiles/` only (D26), and to a real device only when the user does it themself.
- Everything of `Docs/Design/Export.md` stays: only manifest files are replaced or removed, atomic writes, no removal while a source could
  not be read, the game list is merged.
- Tests use made-up data, a fake cache folder in a temporary folder, no real service.

## Design decisions (open to the user's correction; none blocks the work)

- **What is published.** Per included game of an exported system, when the destination has `ExportMedia`:
  every `ScraperGameMediaConfig` with an `OutputTag` that applies to the system and resolves to a file (its own node, or a fallback, as
  the Media tab shows it), and every `ScraperGameMixConfig` with an `OutputTag` whose generated picture is current. Mix sources
  (`MixGameMediaSource`) and system media are not published (as in the old tool). Videos and manuals come in stage 10.
- **Where.** `roms/<system>/media/<tag>/<media name>.<ext>`, and the game list element `<tag>` holds `./media/<tag>/<media name>.<ext>`.
  The extension is the file's own (`png` for a mix).
- **Media name** (fixes the old collision of one ROM stem in two subfolders): the ROM path below the system folder without its last
  extension, subfolders kept (`sub/Game (USA)`). The same name is used for the generated pictures
  (`Generated/<system>/<tag>/<media name>.png`), through one shared class, so export and generation cannot disagree. Two included games
  of a system with one media name (the same folder and stem, another extension) are reported as a problem; the first is used.
- **Precedence** (plan 5.3): a published slot or mix for a tag replaces the source's own medium for that tag for that game; a tag
  nothing publishes keeps the source's medium, as today.
- **Two configurations with one `OutputTag`** for a system are a serious problem in the plan (reported before anything is written); the
  first in configuration order is used.
- **Stale mixes are regenerated while the plan is made** (they are derived data in `Generated/` beside the project; nothing at the
  destination is touched before the user presses Export). A project that was never saved has no `Generated/` folder: its mixes are not
  exported, with one note.
- **Origins.** A published file comes from the scrape cache folder, the `Generated` folder, or a file used where it is (a Pixelcade
  marquee, a local file, a static file). The manifest records which of these and a path (relative to the cache or `Generated` folder
  where it is inside one), with the size and time, so a changed pick (another file), a changed picture (size or time) and a regenerated
  mix are all rewritten, also by Export New Data; a slot that no longer publishes is removed through the manifest like any other file.
- **A scraped file that is recorded and missing on disk** is not published (the slot counts as empty), with a problem line per system as
  for source media.

## Plan

1. **Core: names.** The shared media name; `MixOutputs` uses it (generated pictures of games in subfolders move; they are derived and
   are regenerated). Tests.
2. **Core: what a game publishes.** In the export snapshot (main thread, `ScrapedSlotResolver`, `ScrapeSlotCatalog`,
   `MixGenerator`): per game the published slots and mix outputs; duplicate tags and duplicate media names as problems. Measured for
   5,000 games.
3. **Core: local origins.** Wanted files that are not in a project source: gather (size and time on the worker), plan (origin identity
   takes part in "changed"), copy, manifest. Format version of the manifest unchanged if the new fields can be optional.
4. **Core: generation in the plan.** `ExportPlanBuilder` / `ExportService` run the stale mix generation for the exported systems before
   the gather; its report goes into the plan (counts, failures as problems).
5. **Core: game list.** The published tags replace the source's for the same tag; removed published files drop their tags (the existing
   rule for removed media).
6. **UI.** The plan job runs the generation under the progress dialog (cancel); the plan dialog and the Output panel show the generated
   and published counts; nothing new to click. UI tests end to end with a fake cache.
7. **Documents, optional real-data test, trial.** `Docs/Design/Export.md` (Media), `Mixes.md`, README; `RealExportTests` extended
   (counts only, the trial export folder only). Then the user's trial: first into the trial export folder, then, by the user, to a
   destination they choose.

## Status

- [x] Task document
- [ ] 1 Names
- [ ] 2 What a game publishes
- [ ] 3 Local origins
- [ ] 4 Generation in the plan
- [ ] 5 Game list
- [ ] 6 UI
- [ ] 7 Documents, real-data test, trial
- [ ] Exit: the full workflow, from new project to an updated device, in one application

## Notes / Open questions

- For the user, at the trial: which destination to use for the first export to a real device share (they run it themself).
