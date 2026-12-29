# Stage 9: media in export

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 9 and sections 5.3 (media precedence), 5.4 and 7.3. Design it extends:
`Docs/Design/Export.md`, `Docs/Design/Mixes.md`. The old code it replaces: RetroScraper's `MediaPublisher` (survey 4.4).

## Goal

One export writes ROMs, BIOS, game lists and all media: the scraped pictures of the configured slots and the pictures of the
mixes (composed by the export itself, D29) are written to the destination and named in `gamelist.xml`, beside (and before) the media the sources carry. From here the user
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
  the Media tab shows it), and every `ScraperGameMixConfig` with an `OutputTag` that has a complete layout for the game (as the Media tab's mix cell shows it). Mix sources
  (`MixGameMediaSource`) and system media are not published (as in the old tool). Videos and manuals come in stage 10.
- **Where.** `roms/<system>/media/<tag>/<media name>.<ext>`, and the game list element `<tag>` holds `./media/<tag>/<media name>.<ext>`.
  The extension is the file's own (`png` for a mix, which is composed by the export).
- **Media name** (fixes the old collision of one ROM stem in two subfolders): the ROM path below the system folder without its last
  extension, subfolders kept (`sub/Game (USA)`). The same class (`MediaName`) names every picture the export writes. Two included games
  of a system with one media name (the same folder and stem, another extension) are reported as a problem; the first is used.
- **Precedence** (plan 5.3): a published slot or mix for a tag replaces the source's own medium for that tag for that game; a tag
  nothing publishes keeps the source's medium, as today.
- **Two configurations with one `OutputTag`** for a system are a serious problem in the plan (reported before anything is written); the
  first in configuration order is used.
- **Mix pictures are composed live and by the export only (D29).** There is no `Generated` folder, no index and no Regenerate command: the
  Mix and Media tabs compose in memory, and the export composes on its workers straight to the destination from a plan (a copy of the active
  level, made on the main thread with the snapshot) and records the plan's tag. Nothing at the destination is touched before the user presses Export.
- **Origins.** A published file comes from the scrape cache folder, from a file used where it is (a Pixelcade
  marquee, a local file, a static file), or is composed by the export (a mix; origin kind `Composed`, manifest kind `mix`, identity the `MixTag`). The manifest records which of these and a
  path (relative to the cache folder where it is inside it, the tag for a mix), with the size and time, so a changed pick (another file), a changed picture (size or time) and a mix whose tag changed
  are all rewritten, by the next export (a composed picture is unchanged when its tag is); a slot that no longer publishes is removed through the manifest like any other file.
- **A scraped file that is recorded and missing on disk** is not published (the slot counts as empty), with a problem line per system as
  for source media.

## Plan

1. **Core: names.** The shared media name. Tests.
2. **Core: what a game publishes.** In the export snapshot (main thread, `ScrapedSlotResolver`, `MixPlanBuilder`): per game the published slots and mix pictures (plan and tag); duplicate tags and duplicate media names as problems. Measured for
   5,000 games.
3. **Core: local origins.** Wanted files that are not in a project source: gather (size and time on the worker), plan (origin identity
   takes part in "changed"), copy, manifest. Format version of the manifest unchanged if the new fields can be optional.
4. **Core: composing in the export.** The plan carries the mix plan and an estimated size; the copy task composes, encodes and writes (`ExportComposedMedia`); failures are `ExportFailure`s.
5. **Core: game list.** The published tags replace the source's for the same tag; removed published files drop their tags (the existing
   rule for removed media).
6. **UI.** The plan job runs under the progress dialog (cancel); the plan dialog and the Output panel show the published and composed
   counts and the estimated sizes (see Notes); nothing new to click. UI tests end to end with a fake cache.
7. **Documents, optional real-data test, trial.** `Docs/Design/Export.md` (Media), `Mixes.md`, README; `RealExportTests` extended
   (counts only, the trial export folder only). Then the user's trial: first into the trial export folder, then, by the user, to a
   destination they choose.

## Status

- [x] Task document
- [x] 1 Names (`MediaName`; the Generated folder and `MixOutputs` were removed in the first commit of the stage 9 mix work, D29)
- [x] 2 What a game publishes (scraped slots and mixes: `ExportPublishList`, snapshot; 5,000 games measured, see Notes)
- [x] 3 Local origins (`ExportOriginKind`, gather/plan/copy/manifest)
- [x] 4 Composing in the export (origin kind `Composed`, estimate, `ExportComposedMedia`, copy task, manifest kind `mix`; tests in `ExportMixTests.cpp`)
- [x] 5 Game list (published tags replace the source's per tag; removal drops tags; the same for mixes)
- [x] 6 UI (plan summary and rows with "about", published/composed line, notes and duplicate tags checked, the snapshot under the progress dialog, `RetroExportMediaTests.cpp`; see Notes)
- [x] 7 Documents, real-data test, trial: documents (`Export.md`, README), `RealExportTests` extended and run once into the trial export folder (counts only, see Notes); the user's trial is in the Outcome
- [x] Export New Data removed (D30): the command, `ExportMode::ChangesOnly` and its tests are gone; Export Data is the one full export (no stored mode value existed)
- [x] Exit: the full workflow, from new project to an updated device, in one application (closed at the user's request; an export to a real device has not been reported, see the Outcome)

## Notes / Open questions

- **Decided by the user (2026-12-28), D30:** "Yes, remove Export New Data and keep one Export Data. I think it's a lot clearer to the end
  user to just have the one". Export Data already did everything Export New Data did and also looks at the destination; the command, the
  `ChangesOnly` mode and its tests are removed in this stage. Where this document says "also by Export New Data", read "by the next export".
- The user's first word on the trial (2026-12-28): "It's all looking great."

- **Real-data run (2026-12-28, Release, `RealExportTests.cpp`, counts only, into a new subfolder of the trial export folder; the project
  was loaded in memory and its files were unchanged afterwards):** one system, 50 included games, each publishing one scraped picture
  from the cache and one composed 1920 x 360 mix picture. Snapshot 0.08 s; first plan 0.09 s, add 152 files (estimated 102.0 MB); Export
  Data 5.4 s, 92.0 MB written, 0 failures; second plan: nothing to do; one game excluded, Export New Data: 3 files removed (the ROM and
  its two pictures), game list rewritten; Export Gamelists: nothing written; the game included again: 3 files copied. Every manifest file
  is there with its size, nothing unrecorded is under the root, all 100 published files are there, both sampled composed pictures decode at
  the canvas size, and all 50 ROM paths and 100 media paths of the game list resolve. The 50 composed pictures are 55.9 MB together
  (about 1.1 MB each; the estimate is 1.38 MB each).
- Nothing of this stage has been seen on a real screen by an agent: the dialogs are checked by UI tests on the dummy video driver only.

- **Decided by the user (2026-12-28):** "That sounds like the right approach, compose only at export and drop the Generated folder", with the Media tab still showing every mix composed in place (done in the first commit).

- For the user, at the trial: which destination to use for the first export to a real device share (they run it themself).
- Core step with mixes: a mix configuration with a usable output tag and a complete layout publishes a composed picture (`ExportOriginKind::Composed`); duplicate tags are found by `ExportPublishList` as before and
  the losing mix publishes nothing. `ExportOrigin::identity` holds the tag text for it.
- Origin identity takes part in "unchanged" for local files only; a source file still counts by size and time (the same bytes from another source are unchanged, as before).
- A downgrade-friendly manifest: a local record also writes empty `source`, `sourceId`, `share`, so an older reader loads it as a source file; format version stays 1.
- Snapshot time, 5,000 games, Release: 6 slots 0.19 s; one marquee mix of three layers 0.69 s (Debug 2.98 s; everything else in the snapshot 0.02 s). The plan building (about 145 us a game: a plan, the identity of each layer's file, the tag) is on the main thread. Under a second, so the threads were not restructured.

### What the UI step (6) has to do

The plan has everything the dialogs need; nothing here is wired yet.
- **Plan dialog and Output panel** (`ExportRunPlan`): `composedToCopy` (how many mix pictures will be composed) and `bytesEstimated` (the part of `bytesToCopy` that is only an estimate). When `bytesEstimated != 0`
  show the size with "about" ("add 120 files (about 3.2 GB)"), and `SummaryText()` does not say so yet. Per row, `ExportRunPlanItem::sizeEstimated` (show "about" or "~" before the size) and
  `reason` ("the mix or its pictures changed"). The origin kind (`item.origin.kind == ExportOriginKind::Composed`) tells a composed row ("composed from the mix").
- **Notes** for the games with no complete layout come as `ExportProblemKind::Note` ("N game(s) have no complete layout for <mix>; nothing is published for them"), one per system and mix, from the snapshot.
- **Run result:** `ExportRunResult::bytesCopied` is the real size; a failed composition is an `ExportFailure` whose message starts "the picture cannot be composed".
- **Progress** needs nothing: `bytesTotal` is the estimated total and `bytesDone` never passes it. The verify option does nothing for composed pictures (say so in its tooltip if the dialog has one).
- **Snapshot cost:** the plan job already builds the snapshot on the main thread; with mixes it is longer (see the measurement); the progress dialog should be up before it starts.
- Everything else in step 6 as written above; the stage's "generated" wording in the plan dialog text no longer applies.

### Step 6 (UI), what was done

- `ExportRunPlan::SummaryText`, `ExportPlanReport` and the plan table say "about" for sizes that include an estimate (`ExportRunPlan::SizeText`); the report has the line "Published media: N file(s) from the scrape, M mix picture(s) composed by the export" (only when there are any), rows of kind "mix picture" (detail "composed from the mix" for an Add), and the one media total row for many additions says how many files are mix pictures. `ExportPlanRow` got `sizeEstimated` and `composed`.
- Notes stay last and are never counted; a duplicate output tag is `DuplicateDestination`, which `ExportPlanReport::IsSerious` already made serious, so Cancel is the default (tests added, no change needed).
- The snapshot is now built by `ExportPlanJob` itself (first step: only the label "Reading the project..." so that the dialog is painted; second step: `ExportSnapshotBuilder::Build` on the main thread), through `RetroJobController::StartExportPlan(ExportRequest, command)`. A snapshot that cannot be made now reaches the user through the plan job's end (the same message dialog).
- The export has no verify option in the UI, so there is no tooltip to word; the design document says it does not apply to mix pictures.
- Tests: `App/Tests/Ui/RetroExportMediaTests.cpp` (end to end, with a screenshot case under `RETRO_SHOT_DIR`), new cases in `ExportPlanReportTests.cpp`.
- Step 7: `RealExportTests.cpp` prints the media counts (see `Export.md`, "Trial run"); the run is the real-data note above.

## Outcome

Closed on 2026-12-28 at the user's request ("Close stage 9 and push").

What was built: one export writes ROMs, BIOS, game lists and media. Every scraped slot with an output tag and a file, and every mix with
an output tag and a complete layout, is published to `roms/<system>/media/<tag>/<media name>.<ext>` and named in the game list, before
the source's own medium for that tag. Mix pictures are composed by the export straight to the destination; the destination's manifest
records the mix tag, so a later export composes only what changed. The plan dialog shows the published and composed counts and marks
estimated sizes with "about". Design: `Docs/Design/Export.md`, `Docs/Design/Mixes.md`.

What the user said and decided during the stage:

- They asked what the `Generated` folder held and why pictures were generated at all, and decided: "That sounds like the right approach,
  compose only at export and drop the Generated folder", with the Media tab still showing every mix, composed in place (D29). The folder,
  its index, the Regenerate commands and the generated / stale states of stage 8 were removed.
- After trying the result: "It's all looking great."
- They asked what the difference between Export Data and Export New Data was, and decided: "Yes, remove Export New Data and keep one
  Export Data. I think it's a lot clearer to the end user to just have the one" (D30).

Not reported by anyone:

- The user's own export to a real device share.
- The new plan dialog texts on a real screen (the published line, "about", the mix rows, "Reading the project..."), and the menus after
  Export New Data was removed. No agent has seen any of this stage on a real screen; the dialogs are checked by UI tests on the dummy
  video driver.
- An export of a large collection with mixes: the only real-data run is the one of 50 games in the Notes.

Checks at closing: Debug build with all tests (4 of 4 ctest entries), the headless draw-list check and the Release build passed on the
last code commit.

Known limits, carried forward: a composed 1920 x 360 marquee is about 1.1 MB as PNG; the mix tag includes the paths of the source
pictures, so an export from a machine with another cache folder composes every mix picture once more; the result line of the Output panel
does not say how many of the written files were mix pictures; Export Gamelists adds a published tag when the destination already has the
file; videos and manuals are stage 10. One UI test saw an extra BIOS note in the plan dialog only when all UI tests run together; the
cause was not looked for.
