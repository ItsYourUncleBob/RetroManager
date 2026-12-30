# Videos and manuals as scraped media

Stage 10 part B. A video or a manual is a medium of a game like a picture: it has a slot in the scraper configuration, is scraped from
ScreenScraper into the scrape cache, is shown on the Media tab and is published by an export. It is a file the application never decodes
and never plays: the system's own program opens it.

## Media types and kinds

`GameImageMediaType` ends with three appended values (cache enums are append-only, the tests pin the integers):

| Value | Name | ScreenScraper type | Cache file | Kind |
|---|---|---|---|---|
| 45 | `Video` | `video` | `Video.mp4` | video |
| 46 | `VideoNormalized` | `video-normalized` | `VideoNormalized.mp4` | video |
| 47 | `Manual` | `manuel` | `Manual.pdf` | document |

`MediaKinds` (`App/Src/Scraper/Media/`) is the one place that knows what a type is: `Of(type)` (picture, video, document), the file
extensions each kind allows, the default extension, the default game list tag (`video`, `manual`), the kind icon and
`EffectiveSource`. Every piece of code that assumes a medium is a picture asks it first. The extension of a stored file comes from the
format ScreenScraper states when the kind allows it, else the default.

A cache record of these types has the same shape as any other: `mediaType` is the stored integer, `fileSize` is the real size, width and
height are 0 and the source is ScreenScraper. **The cache format version does not change**: old caches load unchanged (they simply have
no such records) and a new cache with such records is still read by the same code.

## Which source

Only ScreenScraper has videos and manuals. A slot of these types ignores LaunchBox and Pixelcade whatever its `Source` says
(`MediaKinds::EffectiveSource` gives ScreenScraper only; the snapshot builder applies it, and `SlotConfigMatch` applies it so that a node
from ScreenScraper is not judged "source no longer allowed"). Picture-only options (preferred size, dimension matching, static file
fallbacks that are pictures) have no effect on them. The slot's tooltip says so.

ScreenScraper's answer lists the media with their `type`, `format`, `size` and CRC. The medium is chosen with the same region and
support rules as a picture; the url is built by `ScreenScraperClient::BuildGameMediaUrl`, which uses `mediaManuelJeu.php` for `manuel` and
`mediaJeu.php` for everything else. The manual endpoint and the video type strings follow the old tool and are not yet confirmed against the
live service: the optional real-service test (below) is how to confirm them.

## Download

A picture is fetched into memory, decoded and written. A video or manual never is held whole: `ScrapeDownloader::FetchFile` calls the
library's `GDHttpClient::Download`, which streams to `<file>.part` and renames when the whole file arrived; a cancel, an error or a file
over the limit leaves no part file. The library's `Download` takes `maxBodyBytes` as the largest file (0 no limit) and a
`GDHttpProgressListener` that is told the bytes as they are written; the run turns those into `ScrapeRunState::CountFileReceived`.

Validation is by the first bytes (`ScrapeFileCheck`): a video must have an MP4/MOV `ftyp` box, a Matroska/WebM header or an AVI header; a
manual must have `%PDF-` in its first kilobyte; both must have a size above 0 and not be the `NOMEDIA` answer. The engine does not check a
CRC for pictures, so none is checked here; the stated CRC, MD5 and SHA1 are stored in the record.

## The size limit

`ScraperConfig.MaxVideoOrManualMegabytes` (group "Videos and manuals", default 200, 0 = no limit) is the largest single video or manual a
scrape downloads. A file whose stated size is over the limit is not asked for; when no size is stated the transfer is stopped when it
passes the limit and the part file removed. Either way the slot stays empty, the run counts it in `filesOverLimit` and a note tells which
game and how large the file was.

## Progress and report

The progress line shows the bytes of pictures as before and, when a video or manual came, `videos and manuals <size>` beside them.
The report's download line says "bytes of pictures" and a further line appears when there is something to say:

`Videos and manuals: N video(s) (B bytes), N manual(s) (B bytes), N skipped as larger than the limit of the scraper configuration`

## Media tab

A cell of a video or manual slot shows the kind icon (`retro_video`, `retro_manual`, original drawings listed in
`App/Assets/README.md`), the extension under it and, in the detail line, `MP4, 12.3 MB`. A missing one says `No Video` or `No Manual`.
No thumbnail is requested and nothing is decoded. The context menu has **Open in Default Program** and **Show in Folder** (on every cell that shows a file, pictures included, see
`ScraperViews.md`); they hand the file to a `GDFileOpener` (a library interface). `RetroEditorExtensions` makes the opener when it is installed (the
platform's `GDWindowsFileOpener`, through `RetroEditorExtensions::MakePlatformFileOpener`) and gives it to the Media panel, so `RetroStartup::OnEditorCreated`
(what `main()` hands to the launcher) is the one place; tests set a factory that makes a `GDFakeFileOpener` (`UiTestMain.cpp`). Without an opener both are
disabled. A video or manual slot shows the alternatives icon only when there is a candidate other than the one it shows (`AlternativeCandidates`): one
ScreenScraper video or manual, the one shown, has no alternatives. **Use Local Image** is disabled for these cells; the alternatives browser shows the same icons; Bulk Classify does not list
these slots; Add Local Media does not offer them.

## Mixes

A mix layer cannot use such a slot: the plan builder gives the layer an unusable source with the reason
`a Video slot is not a picture and cannot be a layer of a mix`, so the mix is incomplete instead of failing.

## Export

A slot with an `OutputTag` is published like a scraped picture slot: the file is copied (not composed) to `media/<tag>/<name>.<ext>`
under the system's folder and the tag goes into the game list (`video`, `manual` are the defaults of the import). A published tag replaces
the source's own file for that tag; identity, unchanged detection, the manifest and the duplicate-tag conflict are those of pictures. The
size estimate is the real size of the file.

## Tests

`ScrapeVideoManualTests` (engine with fake HTTP: streamed, over limit stated and unstated, no limit, cancel mid-file, failure, not a
video, NOMEDIA, second run from the cache), `MediaKindsTests`, `RetroMediaFilesTests` (Media tab), the export test in
`ExportMediaTests`, `MixPlanBuilderTests`, `SlotConfigMatchTests`, the enum pins and the type-string tests. The fake HTTP client
streams a made-up body in 4 KB steps and can cancel in the middle of a file. No media files are in the repository.

The real-service trial is part of `RealScrapeTests` (`RETRO_REAL_SCRAPE_FILES=1`): one game, one video, one manual, into a scratch folder.