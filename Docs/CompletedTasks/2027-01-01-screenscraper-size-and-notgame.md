# ScreenScraper lookups: send the file size, read "not a game"

Approved by the user on 2027-01-01 (R5 in `Docs/PlanningDocs/CollectionAsSource.md`, 7.4). To be finished before a trial of about 200 lookups.

## Goal

ScreenScraper asks for the file size together with the checksums. The program never sends it, because the user interface passes no ROM folder.
Its answer also says whether the file is a game (`notgame`), which the program does not read.

## Plan

1. **Size.** A game's work item carries where its ROM is: the folder of the source in `SourceForRom` (folder sources only), the system folder and the
   ROM path. The size is read on the worker **just before a real request**, never on the main thread and not for games answered from the cache.
   It follows the checksum convention: for a zip with one file in it the size of that file (from the zip's directory, without unpacking),
   else the size of the file. A missing or unreadable file: no size is sent and the lookup goes on. A lookup by ScreenScraper game id sends no
   size, as today. The unused `romFolder` of the request goes away if nothing else needs it.
2. **`notgame`.** The parser reads it from the game object (a string or a boolean; absent means unknown). `Fill ScreenScraper Cache` and the scrape
   commands count the games marked so and name them in `ScrapeReport.txt`; the summary line says how many, only when there are any. Nothing
   is changed or switched off because of it.
3. The flag must also be known for answers from the cache. The old cache format must not change: read it from the stored raw answer if that is
   cheap (only when a report needs it), else report it for fresh answers only, and say so in the design document.
4. Tests with made-up answers and the fake HTTP client, among them: the request carries `romtaille` with the right number for a plain file, a zip
   with one file and a zip with several; no size when the file is gone; no file access for a cached answer.
5. `Docs/Design/ScreenScraper.md`, `Scraping.md`.

## Status

- [x] Size
- [x] `notgame`
- [x] Tests in Debug and Release, headless check
- [x] Design documents
- [x] Reviewed

## Notes / Open questions

- The flag of a cached answer is read from the stored raw answer (point 3): one small file per such game, on the worker.
- The cache fill writes `ScrapeReport.txt` only when there is a game to name, so that it does not replace a scrape's report for nothing.
- Scrape Metadata does not report the flag. A slot filled from the media cache or from LaunchBox asks for no answer, so its game is not
  looked at by a scrape.
- Nothing was tried against the real service: whether ScreenScraper sends `notgame` in the form read here is for the trial to show.

Checked after the review (2027-01-01): in a trial project of 216 games over 20 systems every game's size is read. What the real service answers, and
the form of `notgame`, is for the trial to show.

## Outcome

Done on 2027-01-01; closed by the user the same day.

- A lookup sends the ROM's size (`romtaille`), and games ScreenScraper marks as not a game are counted and named in `ScrapeReport.txt`. The
  cache format is unchanged. See `Docs/Design/ScreenScraper.md` and `Docs/Design/Scraping.md`.
- Debug and Release tests and the headless check passed. Not yet tried against the real service.
- Possible follow-up: a cache fill reads the stored answers of the games it already knows before it starts, without showing progress; not timed on
  a large collection.
