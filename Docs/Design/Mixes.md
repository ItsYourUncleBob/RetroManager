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
