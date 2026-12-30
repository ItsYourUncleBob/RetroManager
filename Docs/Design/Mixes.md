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
                       |  MixTag::Compute (the tag: the key of the picture in the thumbnail cache)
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

## The tag (`MixTag`)

The tag of a picture is the SHA-1 (hex) of a text that lists, for the **active level only**: the format version (`MixTag::FormatVersion`,
raised when the compositor changes what it draws), the index of the active level, the canvas size, and for every layer in tree order (nested layers
included) its placement and display values, kind, fill colour (solid layers), texture filter, operations with all their values, and, for a layer
with a source, the absolute path, size and modification time of the file. A hidden layer contributes only that it is hidden. Names and ids are not
in it. Numbers are written with 9 significant digits, so the same inputs give the same tag on every run and machine; only the file identity part
differs between machines. A change in an unused fallback level, in another game's picture, or in a layer's name never changes it.

## Where pictures are composed

Mix pictures are **not stored**: there is no folder of generated pictures, no index and no command to make them. A picture is composed from its plan
where it is shown: in the Mix tab (`RetroMixComposeRun`), in the Media tab's mix cells (below), and by the export, which composes it straight to the
destination. So a picture always comes from the pictures scraped now. (Stage 8 wrote them to a `Generated` folder beside the project; D29 of the plan
removed that.) Composing never changes the project: nothing is written to a property, no undo step, the document is not made dirty.

## In the export

The export publishes the picture of every `ScraperGameMixConfig` with an output tag for the games that have a complete layout, composing it straight to the destination; see "Media" in
`Export.md`. The snapshot builds each game's plan with `MixPlanBuilder` (the same call as the Media tab's mix cell), keeps the active level and the `MixTag`; the worker composes and encodes it
(`ExportComposedMedia`), so the file at the destination is the picture the Media tab shows. The tag is the identity recorded in the destination's manifest: the picture is written again when the tag
changes (a layer property, a source picture's path, size or time) and not otherwise. The plan's size for it is an estimate (2 bytes per pixel of the canvas) until the picture is written.

## Threading

The model and the files are read on the main thread (`MixPlanBuilder`). `MixCompositor`, `MixImageOps` and `MixTag` take plain data and may run on any
thread (the thumbnail cache's workers and the export's workers).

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

- **Label** "<configuration name> (mix: <mix name>)". **Second line**: the level that applies, the mix name or "fallback: <name>" ("Marquee Mix",
  "fallback: Plain"); "Feeds another mix - ..." when the configuration has no output tag (its picture is still shown when it has a plan); or "Cannot be
  built: missing Logo" (a warning, no picture, the placeholder "Cannot be built"). Third line "Output: <tag>". The tooltip adds the whole reason
  (`MixPlan::WhyNoLevel()`). A game that was never scraped shows what its plan gives, with no special wording.
- **States** (`MixCellState`): `Picture`, `CannotBuild` (no complete level, or the configuration has no Mix), `Feeds`. They come from the plan alone
  (`MixCellBuilder::Build(builder, game)`, main thread); no file is looked at.
- **The picture** is composed in memory on a worker: `RetroMediaCellModel::Look` gives the cache the key "mix:" + `MixTag::Compute(plan)`
  (`RetroMixThumbnailLoader::KeyOf`) and a `RetroMixThumbnailLoader` that owns a copy of the plan; the media panel's `GDEThumbnailCache` calls its
  `LoadBytes` on a worker, which runs `MixCompositor::Compose(plan)` and encodes a PNG. A placeholder is shown meanwhile. A change that alters the tag asks
  for a new picture; the same tag is served from the cache (no recomposition), and Undo finds the earlier picture again.
- **Actions**: double click, Return or "Edit Mix" selects the configuration in the tree and shows the Mix tab with this game as the preview game
  (`RetroMixEditorPanel::ShowMix(mixId, gameId)`). The slot actions (alternatives, local image,
  lock) are disabled.
- **Decisions.** A mix output is not a media slot: it takes no part in the missing-media badges `[H]`, `[M]`, `[L]` (a mix has no priority) and Bulk Classify does not
  list it. The cells follow the thumbnail-size setting like the others.

### The Mix menu (`RetroMixCommands`, `Collection > Mix`)

Only "Add Marquee Mix" (see below; also in the context menu of the Mixes node). It needs a project, and no scrape or other job running.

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

## Videos and manuals (stage 10)

A slot whose media type is a video or a manual (`MediaKinds::IsFile`) cannot be a mix source: `MixPlanBuilder` treats a layer that names
such a slot as an unusable source, so the mix cannot be built and says why, in the Mix tab and at the export. See
`Docs/Design/VideosAndManuals.md`.
