# Mixes

How a mix is turned into a picture (stage 8, step 3). The data classes are in `App/Src/Data/Mix` (`MixImage`, `MixImageFallback`,
`MixLayer`, the image operations, the sources; see `ProjectData.md`); the code that draws them is in `App/Src/Imaging/` and is part of
`RetroManagerCore` (no UI). Pixelcade marquees, the other half of stage 8's core, are a scraper source and are described in `Scraping.md`
("Pixelcade"). The image operations are those of the library (`GDImage`, `GDImageOps`, `GDPngEncoder`; `GenericDataFramework.md`, "Image operations").

A mix is an image built from other images: layers on a canvas, each showing a scraped picture of the game or its system, a static picture or a
solid colour. It is built in four steps, so that a worker never touches the model:

```
 main thread                         any thread                                main thread
 MixPlanBuilder  ->  MixPlan  ->  MixCompositor::Compose  ->  MixComposeResult
 (reads the model)   (plain data)  (decodes, draws, thread-safe)  (picture + placed geometry)
                       |  MixTag::Compute (the staleness tag)
                       +-> MixGenerator / MixGenerateRun (the files of Generated/)
```

## Layout (`MixLayout`)

The placement of one layer is a pure function of plain numbers (`MixLayoutValues` in, `MixPlacement` out), in the coordinates of the layer's
parent box (the canvas for a top-level layer).

* **Box size** by `SizeMode`. `Natural`: the content's size after its image operations times `Scale`. `FitWithin`: the content fitted into
  `FitSize` keeping its aspect ratio (enlarged when it is smaller), or `FitSize` itself when the layer has no content or a size is 0. `Stretch`:
  `FitSize`.
* **A solid colour has no natural size.** `FitWithin` and `Stretch` use `FitSize`; `Natural` uses `FitSize` on an axis where it is above 0 and the
  parent box on an axis where it is 0 (so a colour layer with the default values covers its parent). `Scale` is not used for a colour. (The tooltip
  of `FillColor` says so.)
* **Top-left** = `Anchor` x parent box + `Pos` - `Origin` x own box. The rotation pivot is `Origin` x own box; the angle is in degrees, clockwise.
* Opacity is clamped to 0..1.
* **Inverse helpers for an editor:** `PosForTopLeft` (the `Pos` that puts the unrotated box at a new top-left; rotating about the pivot moves
  nothing at the pivot, so dragging a rotated layer moves box and pivot together) and `SizeForBox` (`Scale` for `Natural` with content, else
  `FitSize`). Converting a drag back to values is exact for top-level layers; for a nested layer it is exact only while the ancestors are
  unrotated (the placed geometry below reports the corners on the canvas in every case).

## Image operations (`MixImageOps`)

`ImageClip`, `ImageResize` and `ImageTransform` are applied to the decoded file in child order, before the content is placed; the layer's box is
derived from the result. Rules of the old tool:

* **Clip:** nine anchors; size 0 on an axis keeps that axis; a size above the picture is clamped; the offsets use integer division.
* **Resize:** `Uniform` with both targets fits inside the box (integer arithmetic of `QSize::scaled`), with one target keeps the aspect, with scales
  uses `ScaleWidth` (a warning when `ScaleHeight` differs). `Horizontal` and `Vertical` change one axis. **A target and a scale on one axis, a method
  whose field is not set, or a size below 1 make the operation do nothing**, with a warning (an operation with no field at all is inert and silent).
  Warnings are returned as text (`MixComposeResult::warnings`, "Resize: ..."), never logged from a worker. Sizes are rounded half away from zero.
* **Transform:** the picture is turned about its own centre and the canvas grows to the rotated bounds; then the canvas grows by the absolute offset
  of the translation and the picture is shifted by its positive part. Both draw smoothly.

## The plan (`MixPlanBuilder`, `MixPlan`)

`MixPlanBuilder(document).Build(mix, game, system)` reads the model on the main thread and returns a `MixPlan`: plain data, no pointer into the
model, copyable to a worker. It holds, per level (the mix, then each `MixImageFallback` in child order), the canvas size and the layer tree; per
layer the placement values, kind and colour, texture filter, operations, the **resolved source** and its file.

* **Which source.** A layer's own first embedded `MixGameMediaSource` / `MixSystemMediaSource` child wins (more than one, or one together with a
  `MediaConfig`, is a warning); else the configuration its `MediaConfig` refers to: a game source (`MixGameMediaSource` or an ordinary
  `ScraperGameMediaConfig` slot), a system source (`MixSystemMediaSource` or `ScraperSystemMediaConfig`), or a `ScraperStaticImageConfig` (a
  relative path is under the project folder).
* **What it shows is what the Media tab shows.** Game and system sources go through `ScrapedSlotResolver::ResolveGameSource` /
  `ResolveSystemSource`, the same code (`ResolveGameSlot`) that makes the mix input cells, so a layer has an image exactly when its cell does
  (including a system image or static file that fills a game source through a fallback). A source that no `ScraperGameMixConfig` of the system uses
  (so the catalog has no slot for it) is resolved against the game's scraped nodes on its own. With no game, a game source is missing ("no
  game"); with no system, a system source is.
* **The level rule** (the old tool's): a level is *complete* when every visible `Media` layer that has a source (nested layers included) has an
  existing file. Hidden layers (and what is nested in them), solid-colour layers (whatever they refer to) and group layers without a source never
  block. A canvas below 1 pixel makes a level incomplete. The **active level** is the first complete one (the mix, then the fallbacks in order), or
  none. An incomplete level lists what is missing ("Logo: Clear Logo Source has no image (no image scraped)"); `MixPlan::WhyNoLevel()` puts it
  in one sentence.
* **Warnings** (`MixPlan::warnings`): a layer with more than one embedded source, an embedded source together with a `MediaConfig`, a `Media` layer
  with neither a source nor nested layers, a canvas below 1 pixel, a `ScraperGameMixConfig` without a `Mix`.
* The identity of each existing source file (size and modification time) is read when the plan is made, for the staleness tag.
* A builder keeps the resolver's tables, so the plans of thousands of games are cheap (measurements below); call `Refresh()` after the
  configuration or the scraped nodes change.
* `BuildLevel(mix, levelId, game)` makes a plan of one level for an editor (the level of the selected tree item).

## Compositing (`MixCompositor`)

`Compose(plan)` (the active level; an `Error` that says what is missing when there is none) and `ComposeLevel(plan, index, options)` give a
`MixComposeResult`: the picture, the level, the **placed geometry of every visible layer**, and the warnings. Pure and thread-safe: it decodes the
files itself (`GDImage::DecodeFile`, with a pixel limit; a file that cannot be decoded is an `Error` that names the layer), applies the operations
and draws.

* The canvas starts transparent (a transparent picture, not a colour). Layers are drawn **back to front by `ZIndex`, stable** (equal values keep
  the tree order), also among nested layers.
* A layer's content fills its box through `GDImageOps::DrawScaled`: `Bilinear` is the library's `Smooth` (the source is first resized to the box,
  so a reduction is averaged and an enlargement has no translucent border), `Nearest` samples the nearest pixel. A solid-colour layer is a 1 x 1
  picture of `FillColor` drawn the same way (rotation and opacity respected).
* **Nested layers** are placed against the parent's box, drawn over its content, and **never clipped to the parent's box**, only to the canvas.
* **Group opacity and rotation, as the old tool did them.** A layer that has nested layers that draw something is *flattened*: its own content
  and its nested layers are drawn, at the size of the layer's box, on a transparent picture as large as the union of the box and what the nested
  layers occupy (aligned outwards to whole pixels); then that picture is rotated about the layer's pivot and faded by the layer's opacity as a
  whole. So a nested layer's opacity multiplies with those of its ancestors, a parent's rotation turns its children with it, and a faded parent
  does not show its own content through an opaque child. A layer without nested layers is drawn directly (the old tool also made a picture of it,
  at 1:1, so the result is the same up to filtering). This is implemented by flattening, not by composing the transforms directly. A flattened
  picture over `maxGroupPixels` (16 megapixels) or a canvas over `maxCanvasPixels` (64 megapixels) is an `Error`.
* A decoded file is shared by layers that use the same file within one composition.
* `skipMissing` (an editor preview): a layer whose file is missing is left out instead of making the composition an `Error`; its outline is still
  reported.
* **Placed geometry** (`MixPlacedLayer`): the layer id and name, its depth and parent, the unrotated box (left, top, width, height in the
  coordinates of its parent box, which are canvas coordinates for a top-level layer), its own rotation, pivot and opacity, the four corners on the
  canvas with every rotation applied, the sum of the rotations of the layer and its ancestors, and whether anything of it was drawn. Parents come
  before children.

Pixel tests (`App/Tests/MixCompositorTests.cpp`) compare composed pictures exactly with committed references under
`App/Tests/Data/MixReference/` (at most 64 x 64, abstract shapes made by the tests) and also assert hand-computed pixels. Set
`RETRO_WRITE_MIX_REFERENCE=1` to write the references again after an intended change of the compositor (then look at them, and raise
`MixTag::FormatVersion`).

## Staleness (`MixTag`)

The tag of a generated picture is the SHA-1 (hex) of a text that lists, for the **active level only**: the format version (`MixTag::FormatVersion`,
raised when the compositor changes what it draws), the index of the active level, the canvas size, and for every layer in tree order (nested layers
included) its placement and display values, kind, fill colour (solid layers), texture filter, operations with all their values, and, for a layer
with a source, the absolute path, size and modification time of the file. A hidden layer contributes only that it is hidden. Names and ids are not
in it. Numbers are written with 9 significant digits, so the same inputs give the same tag on every run and machine; only the file identity part
differs between machines. A change in an unused fallback level, in another game's picture, or in a layer's name never changes it.

## Generated files (`MixGenerator`, `MixGenerateRun`)

Pictures are **derived data**: they are not in the project and **generating never changes the project**. No property is written (the hidden
`ProcessedImageTags` of `ScraperGame` stays unused), there is no undo step and the document is not made dirty. The tests check this.

* **Which outputs.** Every scraped game (a `ScraperGame`; whether or not the game is included, as the old tool did) times every
  `ScraperGameMixConfig` of the scraper configuration that covers the game's system (`ScrapeSlotCatalog`, the lookup the Media tab uses), with a
  non-empty `OutputTag` and a `Mix`. An empty tag means "feeds another mix" and is not an output.
* **Where.** `<project folder>/Generated/<system id>/<output tag>/<rom stem>.png`; the project folder is the folder of the `.rmproj` (an unsaved
  project cannot generate: the snapshot is an `Error`). The rom stem is the ROM file name of the game's `RomPath` without its folders and its last
  extension. The tag and the stem must be usable as names (`ExportNames::IsSafe`, the exporter's rule: a tag with a path separator is refused). An
  output that cannot exist (an unusable tag or name, a game without a ROM path, a `ScraperGameMixConfig` without a `Mix`, two outputs for one
  file) is reported as one that **cannot be built**, with the reason.
* **Index.** `Generated/<system id>/MixIndex.json` (`{"Version": 1, "Tags": {"<output tag>/<rom stem>": "<tag>"}}`) is written atomically by the
  run. A missing or damaged file is an empty index (everything is stale; the run reports the damage and writes the file again).
* **Modes.** `Stale`: generate when the stored tag differs from the tag now, or the file is missing. `Missing`: only when the file is missing.
  `All`: every output.
* **A stale picture must not be exported:** an output whose mix has **no complete level** for the game has its old file **removed** (and its index
  entry), and the report says why ("removed the old picture: Mix Marquee Mix for Mystic Quest has no complete layout: ..."). With nothing to
  remove it is listed as one that cannot be built. A picture that **cannot be composed** (a source file that cannot be decoded) is a failure in the
  report and its old file is removed too, as it cannot be current. A picture that cannot be **written** (the folder cannot be created or written)
  is a failure; the old file stays (the write is atomic).
* **The run.** `MixGenerator::BuildSnapshot(builder, scope, mode)` (main thread) makes the plans, tags and decisions: scope `Project`, `Systems`
  (`RetroSystem` ids) or `Games` (`RetroGame` ids). `MixGenerateRun::Run(snapshot, cancel, progress, workers)` (blocking, its own threads, no
  model access) composes and writes the PNGs (`GDPngEncoder::EncodeToFile`), then updates the index of each system. Cancelling is prompt; the
  outputs not looked at are counted. The report (`MixGenerateReport`) has the generated, removed, cannot-be-built and failed entries, the count of
  up-to-date ones and the notes. `MixGenerateTask` is a `GDWorkerTask` around it, as `MediaCacheVerifyTask` is around the verifier, so the job of
  a later step is a thin wrapper.
* **For the UI:** `MixGenerator::Query(builder, config, scrapedGame)` says cheaply whether the generated file exists and is current;
  `MixGenerator::ComposeNow(builder, config, scrapedGame)` composes a game's mix at once for a preview (nothing is written).

## Threading

The model and the files are read on the main thread (`MixPlanBuilder`, `MixGenerator::BuildSnapshot`, `Query`). `MixCompositor`, `MixImageOps`,
`MixTag` and `MixGenerateRun` take plain data and may run on any thread; the run starts threads of its own and joins them before it returns.

## Measurements

Made with `RETRO_PERF=1 RetroManagerTests -tc="mix plan and compose*"` (`App/Tests/MixPerfTests.cpp`: 2,000 games sharing one 1920 x 1080 fan
art and one 800 x 300 logo; a 1920 x 360 mix with a stretched fan art layer, a faded solid-colour tint and a fitted, centred logo). Compose time
includes decoding the two files.

| | Debug | Release |
|---|---|---|
| Plans for 2,000 games (`MixPlanBuilder::Build`) | 0.635 s (317 us a game) | 0.279 s (139 us a game) |
| Generate snapshot for 2,000 games (outputs, plans, tags, file identities, index) | 1.083 s | 0.370 s |
| Compose one 1920 x 360 picture, 3 layers | 0.769 s | 0.149 s |

## User interface (stage 8, steps 5 and 6)

Code: `App/Src/Views/RetroMixEditorPanel` (with `RetroMixComposeRun`, `RetroDeferredCall`, `RetroGamePickerDialog`, `RetroGameListModel`); the logic
without a window is in `App/Src/Imaging/` (`MixEdit`, `MixCanvasItems`, `MixEditTarget`, `MixPreviewGames`). Tests: `App/Tests/MixEditTests.cpp`,
`App/Tests/Ui/RetroMixEditorPanelTests.cpp` (fixture `UiMixFixture.h`). The canvas widget is the library's `GDECanvasView` (library design document,
"Canvas view"); nothing was added to the library for this stage. Not seen on a real screen.

### The Mix tab

A fixed tab named "Mix" (icon `layers`) beside "Media" (`RetroEditorExtensions::MixPanel()`).

- **What it shows** (`MixEditTarget::Of`): the level the tree selection belongs to. A `MixImage` shows itself, a `MixImageFallback` that fallback; a
  `MixLayer` (at any depth), an image operation or a source embedded in a layer shows the level that holds the layer, with the layer selected; a
  `ScraperGameMixConfig` shows its mix. A shared source under "Mixes > Media Sources" belongs to no mix. With anything else selected the panel keeps the
  last mix and its header says which ("Mix: Marquee Mix", or "Mix: Marquee Mix > Plain" for a fallback); with no mix ever selected it says "Select a mix
  under Mixes to edit it". When the mix is removed (undo of its creation, closing the project) the panel goes back to that line.
- **The tool rows.** First row: the header, the level picker (the mix, then "<name> (fallback)" for each fallback; choosing one selects that item in the
  project tree, which is what makes the panel show it), Fit, Centre, 1:1 and the zoom in percent. Second row: the preview system (a drop-down of the systems
  that have scraped games, "Super Nintendo (snes, 12 games)"), the preview game (a button that shows the name), Previous, Next and "Follow selection".
- **The preview game.** The first time a mix is shown, the first scraped game (systems in project order, games in scraped order) for which the mix has a
  complete level (`MixPreviewGames::InitialGame`; at most 2,000 games are tried, then the first scraped game is taken); the game stays when another mix is
  shown. A game is a `ScraperGame` whose `RetroGame` is in the project. **The picker:** the toolkit's drop-down copies every item and has no filter, so
  thousands of games would not be usable; the game button opens `RetroGamePickerDialog` instead (a search field over a list view that paints only the rows
  in view; a part of the name, any case; double click or Return chooses). The system drop-down holds systems, which are few. With "Follow selection" on
  (the default), a game selected in the tree (a `RetroGame`, a `ScraperGame` or a node of one) becomes the preview game; turning it on takes the selected
  game at once. A game that has no scraped node can be followed too (nothing resolves for it, so its layers are missing).
- **The picture** is `MixCompositor::ComposeLevel(plan, shownLevel, skipMissing = true)` for the shown level (`MixPlanBuilder::Build` for the whole mix,
  so the status line can say which level applies). The plan is made on the main thread; `RetroMixComposeRun` composes on the application's workers, latest
  request wins (a result of an older request is never delivered). The result is the canvas view's picture and its size the canvas size. It is made again
  when the shown level, the preview game or anything in the project changes (the command stack's `Changed`: property edits in the property panel, a drag,
  undo, redo, a scrape, a selection from Alternatives) and when `RetroScrapeCommands::CacheChanged` says a run changed the cache. Requests are coalesced by
  `RetroDeferredCall` (one recomposition per pass of the main queue, however many changes), and **a result that arrives while another recomposition is
  already asked for is dropped**: it shows the project from before the last edit and would put an outline that is being edited back where it was.
- **Outlines** (`MixCanvasItems`): one canvas item per layer of the shown level, id = the layer's `UniqueId` bits. Visible layers are placed from the
  compositor's `MixPlacedLayer` (its four corners turned back into an unrotated box and a rotation about the pivot), in draw order. **Top-level layers** can
  be selected, moved, resized and rotated. **Nested layers** can be selected, and dragged only while their parent and all ancestors are unrotated (the
  inverse layout is exact only then); below a rotated ancestor they are selectable only and the status line says why. **Hidden layers** (and the layers
  inside them) get an outline too, placed from their own values and the size of their file (image operations and ancestors' rotation are ignored), below
  the visible ones; they can be selected, not dragged. A layer with no box (a Natural layer without a picture has none) shows nothing and is listed in the
  status line. A visible layer whose source is missing keeps the box the core reports (`FitSize` for FitWithin and Stretch).
- **Selection** is synchronised both ways without feedback: a click on an outline selects the `MixLayer` in the tree (and so in the property panel); a click
  on empty canvas selects the level; selecting a layer in the tree selects its outline (`SetSelectedItem` is silent).
- **The status line** under the canvas: which level applies ("For Mystic Quest: Marquee Mix applies", "For Zeta Quest: the fallback Plain applies", "For X:
  no layout is complete: missing Logo: Clear Logo Source has no image"), what the shown level lacks for this game ("... the layers that are missing are not
  drawn"), the plan's structural warnings and the compositor's, the layers with no box, why the selected layer cannot be dragged, and an error ("Cannot be
  composed: ..." for a file that cannot be decoded, "the canvas size is 0 x 50: it must be at least 1 x 1"). With no scraped game it says that only system and
  static pictures can show.

### What a drag writes (`MixEdit`)

During a drag only the outline moves (the canvas view shows the live geometry). **When the drag ends** the model is changed once, in one undo step
("Move Layer", "Resize Layer", "Rotate Layer": a `GDTransaction` of `GDSetPropertyCommand`s on `Transform.*`, never the typed setters). A cancelled drag
(Escape, a lost capture) writes nothing and the outline goes back.

- **Move** writes `Pos` (`MixLayout::PosForTopLeft`, for the layer's anchor and origin; a rotated layer moves box and pivot together).
- **Resize** writes `FitSize` for FitWithin and Stretch and `Scale` for Natural (`MixLayout::SizeForBox`; the content size is the box divided by `Scale`),
  plus `Pos` when the dragged handle moves the top-left. A FitWithin layer keeps its aspect ratio, so the box after the drag may differ on one axis from the
  dragged one (the position is worked out for the box that results, with the dragged top-left kept); the recomposition shows the truth. A solid-colour layer
  is resized by `FitSize` in every mode.
- **Rotate** writes `Rotation` (the canvas view reports (-180, 180]; 270 and -90 are the same direction and are not a change).
- **Arrow keys** nudge the selected outline by 1 canvas pixel (Shift: 10): one undo step for each key press (the toolkit merges property edits that run
  within a short time of each other, but a transaction is one entry and does not merge). The values are read from the model again at each key, so a quick
  burst accumulates correctly before the picture is made again.
- **Rounding:** positions and sizes to 0.01, rotation to 0.1 degree, a scale to 0.001. A value that is the same after rounding is not written; a drag that
  changes nothing writes nothing and makes no undo step.

### Mix cells in the Media tab

Code: `Imaging/MixCell`, `MixCellBuilder` (core, no window); `Views/RetroMediaCellModel` (a `MediaCell::Kind::Mix` cell for each), `RetroMixThumbnailLoader`,
`RetroMediaPanel`. One cell for each `ScraperGameMixConfig` that applies to the game's system (`MixPlanBuilder::Resolver().MixConfigsOf`), after the slot cells.
A configuration with an output tag and one without ("feeds another mix") are both shown; the second says "Feeds another mix".

- **Label** "<configuration name> (mix: <mix name>)". **Second line**: "Generated - Marquee Mix", "Stale - ...", "Not generated - ..." (the text after the dash is the level
  that applies: the mix name, or "fallback: <name>"), "Feeds another mix - ...", or "Cannot be built: missing Logo" (a warning, no picture, the placeholder "Cannot be built").
  Third line "Output: <tag>". The tooltip adds the whole reason (`MixPlan::WhyNoLevel()`), the output path relative to the project and, for a game that has not been
  scraped, that no picture is generated for it yet.
- **State** comes from `MixGenerator::Query` (the tag of what would be made now against the file on disk and the index): Generated = the file is current, Stale =
  a file exists and is out of date, Not generated = no file. The state is worked out when the cells are built (on the main thread, from the index in memory).
- **The thumbnail** is a worker's job (`RetroMixThumbnailLoader` through the media panel's `GDEThumbnailCache`, key "mix:" + `MixTag::Compute`): the generated file when it
  is current, else the composite of the plan, cut to the thumbnail size. A change that alters the tag asks for a new picture; the same tag is served from the cache.
- **Actions**: double click, Return or "Edit Mix" selects the configuration in the tree and shows the Mix tab with this game as the preview game
  (`RetroMixEditorPanel::ShowMix(mixId, gameId)`); "Regenerate" makes this output for this game (scope Games, mode All). The slot actions (alternatives, local image,
  lock) are disabled. **"Show Generated File" is not offered**: nothing in the application opens a folder in the file manager, and none was added.
- **Decisions.** A mix output is not a media slot: it takes no part in the missing-media badges `[H]`, `[M]`, `[L]` (a mix has no priority) and Bulk Classify does not
  list it. The cells follow the thumbnail-size setting like the others.

### Generating (`RetroMixCommands`, `Collection > Mix`)

"Regenerate Stale Mix Images" and "Regenerate All Mix Images" (also in the context menus where a scope is selected; no chord). **Scope** (`MixGenerateScope`): the selected
games, else the selected systems, else the project. The snapshot is made on the main thread (`MixGenerator::BuildSnapshot`), the job (`MixGenerateJob`, a
`RetroRunnerJob`) runs `MixGenerateTask` on a worker under the modal progress dialog ("Generating mix images: 12 of 40") and can be cancelled. It writes only under
`<project folder>/Generated`. When it ends the Output panel gets "<command>: Mix images: 120 generated, 30 up to date, 4 removed, 2 cannot be built" and the
report text (`MixGenerateReport::Text`), the status line gets the same first line, and the Media tab's cells are made again. A project that has never been saved
says "Save the project first" in a message and does nothing. The scrape guard (`RetroScrapeCommands::BeginExternalRun`) keeps a scrape and a generation from
running at once, so both commands need a project that has a scrape cache folder. The document is not changed: it does not become dirty and the undo stack is
untouched.

### Review Pixelcade Matches (`RetroPixelcadeReviewDialog`)

`Collection > Scrape > Review Pixelcade Matches...` (scope: selected games, else the selected system, else the project) lists `PixelcadeReviewList::Build` in a modal
dialog, 24 rows to a page like Bulk Classify. A row: the game, its ROM file name, the candidate marquee file name and the score (87%), with the marquee as the picture
(decoded on a worker). **Accept** (`PixelcadeAccept::Accept`: the slot gets the Pixelcade marquee, locked, one undo step "Accept Pixelcade Marquee"), **Skip** (the row
leaves for this session; nothing is written), **Accept All Shown** (`PixelcadeAccept::AcceptAll`: the page, one undo step "Accept N Pixelcade Marquees"; a row that is
refused, for example because it was locked meanwhile, stays and a message tells why). Double click accepts. The line "12 questionable matches; 3 accepted[; 2 skipped]"
shows progress. Empty states say why: the folder is not set ("Set ScraperConfig.PixelcadeMarqueesPath ..."), the folder does not exist, no slot of the
configuration has a level with the source PixelcadeOnly, nothing to review. After a scrape the scrape log adds "N Pixelcade marquees to review: Scrape > Review
Pixelcade Matches..." when there are some. The dialog closes with the project.

### Add Marquee Mix (`MarqueeMixTemplate`, core)

Command "Add Marquee Mix" in `Collection > Mix` and on the context menu of the Mixes node. One undo step ("Add Marquee Mix"; `GDTransaction`), names that collide get " 2", " 3"
(`FreeName`). It adds:

- Shared sources under Mixes > Media Sources: "Marquee Source" (`Marquee`, `PixelcadeOnly`, fallback "Scraped Marquee": `Marquee`, any source), "Logo Source" (`ClearLogo`,
  fallbacks "Carbon Wheel" `WheelCarbon`, "Steel Wheel" `WheelSteel`), "Fan Art Source" (`FanartBackground`, fallback "Screenshot").
- Mix "Marquee Mix", 1920 x 360. Layout: layer "Marquee" (the marquee source, Stretch, FitSize 1920 x 360). Fallback "Logo over fan art": "Background" (fan art; resized
  Uniform to width 1920, then clipped Centre to 1920 x 360), "Shade" (black solid colour, opacity 0.35, Stretch 1920 x 360), "Logo" (FitWithin 1500 x 300, anchor and origin
  0.5). Fallback "Logo over colour": "Background" (solid colour 24, 24, 28) and "Logo".
- A configuration "Marquee" with the output tag `marquee`, in the first `ScraperGameConfig` (when there are several the Output panel names it and says to copy it).
  When a configuration already publishes `marquee` no second one is added and the Output panel says so; the mix is still added.

### Known limits of step 6

Not seen on a real screen (headless tests only). No "Show Generated File". The cells' state is worked out when the Media tab is built, not by watching the disk. The
generation commands need a project with a scrape cache folder (they share the scrape guard). Accept All Shown can leave an empty ScraperSystem/ScraperGame node for a row
that is then refused.
