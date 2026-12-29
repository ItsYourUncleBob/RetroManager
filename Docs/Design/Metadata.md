# Text metadata (Scrape Metadata, core)

Stage 10, part A (`Docs/Tasks/2026-12-29-metadata-legacy-import-polish.md`); plan decision D28. The core has no UI: everything is in
`App/Src/Scraper/Metadata/` (target `RetroManagerCore`) and is tested without a window (`MetadataParserTests`, `LaunchBoxTextTests`,
`MetadataRunTests`). The commands and dialogs that call it are step A4.

## The fields

`MetadataField`: Name, Description, Rating, ReleaseDate, Developer, Publisher, Genre, Players, Family. Each is an optional value in the plain struct
`MetadataText` (rating is 0 to 1, date is the game list form `yyyyMMddT000000`). A source never invents a value: a field it has nothing for stays empty,
and an empty field never changes a game.

| Field | ScreenScraper (`jeu` of the stored raw answer) | LaunchBox (`Metadata.xml`, by `DatabaseID`) |
|---|---|---|
| Name | `noms`, by region priority | `Name` |
| Description | `synopsis`, by language list | `Overview` |
| Rating | `note` / 20 | `CommunityRating` / 5 |
| ReleaseDate | `dates`, by region priority | `ReleaseDate`, else `ReleaseYear` |
| Developer, Publisher | `developpeur`, `editeur` | `Developer`, `Publisher` |
| Genre | `genres`, by language, joined ", " | `Genres` (`;` becomes ", ") |
| Players | `joueurs` | `MaxPlayers` when above 0 |
| Family | `familles` | (none) |

Text is cleaned by `MetadataTextCleaner` (one pass of entity decoding, named and numeric; CR LF and CR become LF; control characters dropped; trimmed).
Dates of any precision (year, year-month, full, ISO with time) become the game list form after a calendar check (`MetadataDate`).
The JSON shapes of ScreenScraper's answer were written from the API's documented field names and tolerant parsing; they were **not** checked against a
live answer in this step (no real service is used by the tests). The first real run is the check.

## Selection inside one source

`MetadataRegionTable` is the one place with the region to language table. Names and dates: the first entry of the project's region priority
(`ScraperConfig.RegionPriority`) that has one, then the answer's world/any entries. Description and genres: the languages list
(`ScraperConfig.MetadataLanguages`; default `en`, then the languages of the project's regions in priority order, then any text).

## ScreenScraper: asked once

A game's text is the raw `jeuInfos` answer the cache fill stores (`ScreenScraperRawStore`). For a game the runner takes, in order: the stored raw
answer under its ScreenScraper id; the shard entry (a remembered "not found" is not asked again; an entry with an id gets its raw answer); otherwise one
request through `ScreenScraperGameCatalog` (same client, throttle, retries and cache lock as the cache fill, so there is no second way to call the
service; the answer is stored for next time). A shard entry kept by an older version without a raw answer is asked once (the catalog replaces the
shard-only entry when `ignoreShard` is set). Without credentials or a connection ScreenScraper is simply not used, and stored answers are still read.

## LaunchBox

Games with no ScreenScraper identity are found by name, the others by the resolver's `DatabaseID`; the text is read from the index (see
`LaunchBox.md`, section 6). `LaunchBoxTextSource` converts a record to `MetadataText`.

## Settings

| Setting | Where | Meaning |
|---|---|---|
| `MetadataSource` (`ImageSource`, default `Any`) | `ScraperConfig`, group Metadata | `Any` is the same as `ScreenScraperFirst`; `...First` lets the second source fill only what is still empty; `...Only` never asks the other. `PixelcadeOnly` counts as `Any`. |
| `MetadataSource` | `ScraperSystemConfig` | `Any` here means "use the project's"; the first covering system configuration that chooses wins for its systems. |
| `ScrapeGameNames` (bool, false) | `ScraperConfig` | Whether the name is scraped at all. |
| `MetadataLanguages` (list) | `ScraperConfig` | Languages for description and genres. |

## Merge and origins

`MetadataMerger` (pure): per field, the sources in the chosen order; the first value found wins; the second is asked only when a wanted field is still
empty (`NeedsNext`). `MetadataChangePlanner` (pure) compares the merged text with the game's current values and origins (`MetadataGameState`):

- a field whose origin is `User` is never changed;
- any other origin (or none) is replaced by a non-empty scraped value that differs (rating: by more than 0.0005);
- a field the sources have nothing for is left alone;
- the name is considered only when `ScrapeGameNames` is on, and never when the origin is `User`.

`MetadataOrigin` gained `ScrapedScreenScraper` and `ScrapedLaunchBox` (appended after `Identified`, so stored values do not move; `Scraped` stays for
what older projects hold). `IdentifyPlanner` protects both as it protects `Scraped`.

**What is keyed by the name** (checked for `ScrapeGameNames`): the export manifest's `game` names are display only; media file names come from the ROM
path; `OurRanking` is stored on the game, not recomputed from the name; the scrape cache is keyed by `ScraperGame.CacheName`, which the applier fixes
(creating the `ScraperSystem` and `ScraperGame` nodes if needed) before it renames; game names need not be unique (`GD_NAME_UNIQUE(false)`).

### Known gap: editing a field does not set origin `User`

Editing a text field in the property panel or the games table runs a `GDSetPropertyCommand` on the command stack from the library
(`GDESelectionBinder::RunCommands`, `GDEDataTableModel`) and does not touch `MetadataOrigins`. Nothing in the library lets the application add a
command to the same undo step, or learn what the command was (`GDCommandStack::Execute` is not virtual and only `Changed` fires; `PropertyChanged`
also fires on undo, redo and the application's own commands). A RetroManager-only observer could not tell these apart or join the undo step, so none was
built. What is needed in the library: a signal or hook around `Execute` that carries the command (or a way to let the application extend the command
before it is pushed), so RetroManager can set `MetadataOrigins[field] = User` in the same step. Until then a scrape treats typed values as scraped
values, unless the origin is set another way; merge and apply honour `User` fully (tests set it directly).

## The run

1. **Snapshot** (main thread): `MetadataSnapshotBuilder::Build(document, request, systemTable[, cacheNames])`. Scope is project, systems or games (only
   included games, unless games are named); it wraps the cache-fill snapshot (so hashes, ids and cache names are the same), reads each game's values and
   origins into plain states, the preferences, and the source choice per system.
2. **Run** (worker): `MetadataRunner::Run(snapshot, cancel, sink)`. Per game: skip when every field is the user's (`AllUser`, no request); take the first
   source's text; ask the second only when needed. Counters are reported to an `MetadataRunSink` (`MetadataProgress` is a thread-safe view).
   Cancel is polled between games; a cancelled run returns what was done.
3. **Apply** (main thread): `MetadataApplier::Apply(document, stack, run)` is **one transaction** ("Scrape Metadata"): it re-plans against the live
   state (so edits made while the run was going are respected, and a game that has left the project is counted, not an error), sets the properties,
   renames if the name is on, and writes one `MetadataOrigins` command per changed game. One undo restores values and origins (and the created scraper
   nodes); a run that changes nothing makes no undo step.
4. **Report** (`MetadataReport`): games looked at, changed, unchanged, gone, skipped because all fields are the user's, not found (first N names), fields
   filled in total, per source and per field, names changed, requests, failures with safe texts (no credentials, passwords or URLs with them).

`MetadataRunTask` is the `GDWorkerTask` that does steps 1's services connection and 2 for the UI.

## Measurements

Made-up data, Debug build unless said (`RETRO_PERF=1`, tests tagged `[perf]`):

| What | Debug | Release |
|---|---|---|
| Scrape Metadata of 5,000 games from stored answers: snapshot | 0.155 s | 0.007 s |
| the same: run (5,000 raw answers read and parsed) | 5.469 s | 0.835 s |
| the same: apply (40,000 fields, one transaction) | 1.976 s | 0.103 s |
| Index of 50,000 made-up games with text (47.4 MB `Metadata.xml`, 600-character overviews): build | 6.70 s | 1.04 s |
| the same without text (5.2 MB): build | 3.49 s | 0.27 s |
| Index file with / without text | 39.4 MB / 5.9 MB | same |
| Image part load, with / without text in the file (mean of 10) | 8.8 ms / 8.0 ms | 2.4 ms / 2.4 ms |
| Text load, on first use only | 39 ms | 32 ms |

Image-only readers load the same in both: the text section is skipped. Building is slower and the file larger because the text is stored; no real
dump (about 500 MB) was measured in this step, so the real build time, file size and peak memory still need a check (A5).

## Not done / for later

Origin `User` on edit (needs the library, above); a check against live ScreenScraper answers and the real LaunchBox dump (the text records cost real
build time and file size, see `LaunchBox.md`); A4's commands and dialogs.
