# Stage 8: mixes and marquees

Plan: `Docs/PlanningDocs/RetroManagerPlan.md`, stage 8 and section 5.7. Facts about the old code: `Docs/PlanningDocs/SourceSurvey.md` 4.1
(mix classes), 4.4 (generated images) and 3.3 (marquees).

## Goal

A mix is an image built from other images: layers placed on a canvas, each showing a scraped picture of the game or of its system, a static
picture or a solid colour. This stage builds mixes for real: the compositor, the editor in which a mix is laid out and seen for any game,
the mix previews in the Media tab that stage 7 left out, and the generated files that stage 9 will export. Marquees become ordinary scraped
and mixed media: Pixelcade marquees are a scraper source, and the generated marquee strip is a mix with a fallback.

The data classes exist since stage 2 (`App/Src/Data/Mix`, `ScraperGameMixConfig`, the solid-colour layer, `ImageSource::PixelcadeOnly`,
`ScraperConfig.PixelcadeMarqueesPath`, the system table's `PixelcadeId`). Nothing reads them yet except the Media tab, which shows mix
inputs as cells.

## Plan

1. **Library: image operations** (`GDImage`, UI-free; in GenericDataEditor with its own task document). A blank or filled image; crop;
   resize to an exact size (area average when shrinking, bilinear when enlarging, nearest on request); draw one image onto another through
   an affine transform (scale, rotation, translation) with an opacity and a filter, source-over on premultiplied colour; fill a rectangle;
   encode PNG to memory and to a file. No new third-party code: the vendored libraries only.
2. **Library: canvas view** (a widget; same task document). One picture with pan and zoom (wheel about the pointer, drag to pan; Fit,
   Centre, 1:1), and over it items that are rotated rectangles in picture coordinates: outline, selection, move by dragging, resize and
   rotate handles, hit testing in z order. The widget knows nothing about what an item is; it reports what the user did (begin, change, end
   of a drag) so that the application can make one undo step of it. Tests drive it with injected input; a demonstration in TestDataEditor.
3. **Core: `App/Src/Imaging`** (no UI, no model access on workers):
   - `MixLayout`: the placement of a layer (the old `ComputePlacedLayout`): box size from `SizeMode` (Natural: content size times `Scale`;
     FitWithin: content fitted into `FitSize` keeping its aspect; Stretch: `FitSize`), top-left from `Anchor` of the parent box plus `Pos`
     minus `Origin` of the own box, rotation about the origin point, opacity clamped to 0..1.
   - Image operations on a layer's content in child order: `ImageClip` (anchor and size), `ImageResize` (uniform, horizontal, vertical;
     target pixels or scale; conflicting fields make the operation do nothing, with a warning), `ImageTransform` (rotation, translation).
   - `MixPlan`: a snapshot of one mix for one game, built on the main thread: the active level, and per layer its placement values, its
     operations and the file its content comes from. The source of a layer is its embedded `MixGameMediaSource` / `MixSystemMediaSource`
     (first one wins), else its `MediaConfig` reference; a game source resolves through the scraped media of the game exactly as the Media
     tab resolves it (`ScrapedSlotResolver`), a system source through the system's media, a `ScraperStaticImageConfig` to its file.
   - The level rule of the old tool: the mix itself when every visible layer that has a source resolves to an existing file (nested layers
     included; hidden layers and solid-colour layers never block), else the first `MixImageFallback` for which that holds, else nothing.
   - `MixCompositor`: plan in, `GDImage` out, pure and thread-safe. Layers back to front by `ZIndex` (stable); a layer's own content is
     drawn into its box, its child layers over it, never clipped to the parent's box, only to the canvas.
   - Staleness: a tag per game and output tag made from the mix definition (every value that changes the picture), the level that applies
     and the identity of each source file (path, size, time). Own scheme: the old tool's SHA-1 values are not reproduced.
   - Generated files: `Generated/<system id>/<output tag>/<rom stem>.png` beside the project file, with the tags in an index file in that
     folder. **The project is not changed by generating** (the hidden `ProcessedImageTags` property stays unused): generated pictures are
     derived data, they do not belong in the undo history or make the project dirty.
   - Pixel tests against small made-up reference images.
4. **Core: Pixelcade as a scraper source** (`App/Src/Scraper/Pixelcade`): an index of `PixelcadeMarqueesPath` (`<pixelcadeId>-<rom>.jpg`
   or `.png`), a matcher (ROM base name exactly, then normalised, then by title with the existing title matching; a score), and the engine:
   a chain level with `PixelcadeOnly` asks the index. A confident match (score 0.85 or more, the old threshold) becomes the slot's media
   node with source Pixelcade, pointing at the file where it is (nothing is copied into the scrape cache, which has no Pixelcade value).
   A questionable match (0.5 to 0.85) is **not applied**: it is listed for review, and the user accepts the ones that are right. No match
   is a definitive "nothing", so the fallbacks of the slot are tried.
5. **UI: mix editor** (a "Mix" tab): the mix or fallback level of the selected tree item on the canvas, composited by the core for a
   preview game (system and game pickers; the last selected game by default), so that what is seen is what is generated. Layer outlines
   over the picture; selecting a layer selects it in the tree and the reverse; dragging moves it (`Pos`), handles resize it (`FitSize` or
   `Scale`, by `SizeMode`) and rotate it, one undo step per drag; Fit, Centre, 1:1; a line that says which level applies to the preview
   game and what is missing when none does. Compositing runs on a worker, latest request wins.
6. **UI: mix previews, generating, marquees**:
   - Media tab: a cell per `ScraperGameMixConfig` of the game showing the composite, the level that applies, or what is missing.
   - Commands: Regenerate Stale Images and Regenerate All Images (project, system, game) as a job with progress and a report.
   - Review Pixelcade Matches: the questionable matches with both pictures' names, the score and the marquee itself; Accept sets the slot
     (locked, since the user chose it).
   - Add Marquee Mix: creates, in one undo step, a 1920 x 360 mix (the Pixelcade or scraped marquee stretched over the canvas; fallback:
     the logo fitted and centred over the fan art, resized to cover and clipped; second fallback: the logo over a solid colour), its
     sources and a `ScraperGameMixConfig` with output tag `marquee`. The canvas size is a property the user can change.
7. **Trial and documents**: a trial on a disposable copy; `Docs/Design/Mixes.md`, README, wording for `CLAUDE.md` (proposed, not edited by
   agents).

Not in this stage: writing mixes and scraped media to a destination (stage 9, which reads `Generated/`); text metadata (stage 10); shader
processed images (the old `ProcessedGameImageConfig` was not carried over).

## Status

- [x] Task document
- [x] 1 Library: image operations (2026-12-28; `GDImageOps`, `GDAffine2D`, `GDPngEncoder` on the vendored miniz; an enlarged picture is resized
      first so that a whole-pixel box is filled edge to edge)
- [x] 2 Library: canvas view (2026-12-28; `GDECanvasView`; never seen on a real screen yet)
- [x] 3 Core: layout, operations, plan, compositor, staleness, generated files (`App/Src/Imaging`, `Docs/Design/Mixes.md`; 1920 x 360 compose 0.15 s Release; 61 new tests)
- [x] 4 Core: Pixelcade source (`App/Src/Scraper/Pixelcade`, `Docs/Design/Scraping.md` "Pixelcade"; outcome `ScrapeOutcome::Pixelcade`; review list for 5,000 games 0.07 s Release)
- [x] 5 UI: mix editor (2026-12-28; `RetroMixEditorPanel`, core `MixEdit`/`MixCanvasItems`/`MixEditTarget`/`MixPreviewGames`; 16 core and 16 UI test cases; never seen on a real screen)
- [x] 6 UI: mix previews, generate commands, Pixelcade review, Add Marquee Mix (2026-12-28; `RetroMixCommands`, `RetroPixelcadeReviewDialog`, mix cells in the Media tab, core `MixCell`/`MarqueeMixTemplate`/`PixelcadeAccept::AcceptAll`; never seen on a real screen)
- [x] 7 Trial and documents (documents written: `Docs/Design/Mixes.md`, README. Read-only look at real data, 2026-12-28, counts only
      (`App/Tests/RealPixelcadeTests.cpp`, optional): 13,849 marquees of 38 systems indexed in 0.07 s; of 196 included snes games 159
      find a marquee confidently, 2 are questionable, 35 have none; of 50 included nes games 47, 0 and 3; matching 3,990 games takes
      0.02 s; a sample of 26 marquees decodes and all are 1920 x 360. No agent has seen this stage on a real screen: the
      user's trial, in the Outcome below, is the only look at it.)
- [x] Exit: define a mix, see it for any game in the editor; a marquee mix shows the Pixelcade marquee where one exists and the composite
      elsewhere

## Notes / Open questions

- **The user's trial so far (2026-12-28, their own report):** they scraped all of NES and saw both Pixelcade marquee matches and marquees that
  had to use the mix; "It's working great." The rest of the trial list (dragging layers in the Mix tab, the Regenerate commands, the review
  dialog) has not been reported.

- Decisions taken at the start, open to the user's correction (none blocks the work):
  - Generated pictures and their tags live in `Generated/` beside the project file and never change the project.
  - The editor shows the core's composite, with outlines over it, so the draw list needs no rotated pictures and the editor cannot differ
    from the generated file.
  - Questionable Pixelcade matches are never applied on their own (the old tool applied them and logged a line). A game name that only
    starts a marquee's name is questionable too (the old tool called it confident): it is often a sequel. In the user's folder about one
    `snes` name in ten is another name plus extra words.
  - The old automatic background colour of a generated marquee (picked from the logo) is not ported: the solid-colour layer has one fixed
    colour per mix.
  - The old rule "the wheel stands in for the marquee when there is no marquee screen" is configuration (plan 5.7): do not define a marquee
    output.
- For the trial the user named their folder of Pixelcade marquees (about 13,800 pictures). Agents only read it, and its path is not written
  into any tracked file.
- The user dropped the stage 10 check that the old RetroScraper tolerates new media type ids ("Dropping it is fine", 2026-12-28).
- Step 6 known limits and decisions: nothing seen on a real screen; no "Show Generated File" (no helper opens a folder); mix outputs do not count in the missing-media
  badges; the generate commands share the scrape guard, so they need a project with a scrape cache folder; Accept All Shown can leave a harmless empty ScraperSystem/ScraperGame
  node for a refused row; the Add Marquee Mix configuration goes into the first ScraperGameConfig; nested layers can be dragged only while their ancestors are not rotated.

## Outcome

Closed on 2026-12-28 at the user's request ("Everything looks great. Let's mark this stage as finished and commit and push everything").

What was built: image operations and a PNG encoder, and a canvas view, in the library; in the application the mix layout, compositor,
staleness tags and generated files (`App/Src/Imaging`), the Pixelcade marquee source (`App/Src/Scraper/Pixelcade`), the Mix tab, mix
cells in the Media tab, the Regenerate commands, Add Marquee Mix and the Pixelcade review dialog. Design: `Docs/Design/Mixes.md` and the
Pixelcade section of `Docs/Design/Scraping.md`.

What the user reported from their own trial:

- They scraped all of NES and saw both Pixelcade marquee matches and marquees that had to use the mix: "It's working great."
- They then scraped snes and reported "Everything looks great."
- They asked whether their six ScreenScraper threads were being used, and approved both changes that followed
  (`2026-12-28-screenscraper-thread-visibility.md`).
- They approved the `CLAUDE.md` wording for this stage (the two new source folders, `Generated/`, the design document).

Not reported by anyone (checked by tests and headless runs only):

- Dragging, resizing and rotating layers in the Mix tab on a real screen.
- The Regenerate Stale and Regenerate All commands, and the states of the mix cells in the Media tab.
- The Review Pixelcade Matches dialog and Add Marquee Mix.
- A real drag of a file from Explorer.

Checks at closing: Debug build with all tests (4 of 4 ctest entries), the headless draw-list check and the Release build passed on the
last code commit.

Known limits carried forward are in the Notes above. For stage 9: `MixOutputs::RomStem` should be shared with the export, and
`PixelcadeReviewList` treats the system-images scope like the whole project.

Superseded in stage 9 (D29, 2026-12-28): at the user's request the Generated folder, its index, the Regenerate commands and the generated / stale states were removed; mix pictures are composed live in the Mix and Media tabs and by the export.
