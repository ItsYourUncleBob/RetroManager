# ScreenScraper client

Code: `App/Src/Scraper/ScreenScraper/` (target `RetroManagerCore`, no UI). Tests: `App/Tests/ScreenScraper*Tests.cpp`, answers made up
in `App/Tests/Support/TestScreenScraperAnswers`. The scrape job and the cache-fill job (task `2026-12-27-scraper-core-and-cache`) are built
on these classes; the media cache stores are separate (`App/Src/Scraper/Cache`).

## Endpoints used

Base `https://api.screenscraper.fr/api2/`, all GET, `output=json` on the information endpoints.

| Endpoint | Used for | Class method |
|---|---|---|
| `ssuserInfos.php` | the account's limits | `ScreenScraperClient::UserInfo` |
| `jeuInfos.php` | one game's data and its `medias[]` | `GameInfo` |
| `systemesListe.php` | all systems with their `medias[]` | `SystemList` |
| `mediaJeu.php` | one game media file | `BuildGameMediaUrl` |
| `mediaSysteme.php` | one system media file | `BuildSystemMediaUrl` |

Every URL starts with `devid`, `devpassword`, `softname` (`RetroManager`), `output=json` (information endpoints only: the media
endpoints stream the file and `output=json` would corrupt it), then `ssid` and `sspassword` when the user pair is set (anonymous
access is allowed and often closed under load), then the parameters of the call. Values are percent-encoded UTF-8; the media
selector keeps `(` and `)`: `type(region)[support]`, for example `support-texture(us)[1]`. A multi-support type (`support-2D`,
`support-3D`, `support-texture`) without `[n]` answers NOMEDIA for every region of a multi-disc game, so the entry's `support` is always
passed on.

## Identification order (`jeuInfos.php`, `ScreenScraperGameQuery`)

1. `gameid` known: only `gameid` is sent (the server ignores everything else).
2. Else `systemeid`, then each of `md5`, `crc`, `sha1` that is known, then `romnom` and `romtaille` (when > 0). The file name is always
   sent with the hashes: ScreenScraper matches by checksum first and by name in the same request, and the hash of a CHD container is often
   not in its database (a CRC alone answers 404, with the file name it finds the game).

Hashes come from the game list or from Compute Hashes; ROMs are never hashed for a lookup.

**The size (`romtaille`)** is read by `RomSizeReader` on the worker, just before a real request is made: never on the main thread, not for
an answer from the cache and not for a lookup by game id. The snapshot gives each game the folder of the source in its `SourceForRom`
(folder sources only, either layout of `ShareFolder`), its system folder and its ROM path. The size follows the checksum convention
(`RomHasher`): for a zip with one file in it the size of that file, from the zip's directory without unpacking; else the size of the file.
A file that is missing or cannot be read, a ROM from a disk image or from no source: no size is sent and the lookup goes on.

## "Not a game"

The game object of an answer may say `notgame` (a string or a boolean; absent or anything else is unknown). The parser gives it as
`ScreenScraperGameInfo::notGame`. The cache fill and the scrape commands count the games marked so and name them in `ScrapeReport.txt`, and
their summary line says how many, only when there are any. Nothing is changed or switched off because of it.

The shard does not hold the flag (its file format is the old tool's and does not change). For an answer from the cache it is read from the
stored raw answer (the raw store, below), one small file per such game, when the answer is used; the fill also reads it for the games it does
not ask again. An entry without a stored raw answer (an old tool's cache) is unknown and not reported.

## Answers and errors

`ScreenScraperError`: Ok, Network, AuthFailed, NotFound, ThreadLimit, DailyQuotaExceeded, TooManyUnrecognized, ApiClosed,
SoftwareNameBlacklisted, ParseError, Cancelled. A call returns `std::expected<T, ScreenScraperFailure>` (error, HTTP status, text).

`ScreenScraperErrors::Classify(httpStatus, body)`: a status that names the problem wins (401/403 login, 423 closed, 426 blacklisted,
429 threads or per-minute, 430 daily quota, 431 too many unrecognised); a 401 whose body says closed is ApiClosed. Otherwise the body is
searched, case ignored, in this order: `non trouv` (not found), `blacklist`, `quota`, `ferm` / `closed`, `devid` / `login` / `password`
(auth), `erreur` / `error` (parse error). ScreenScraper sometimes answers HTTP 200 with a plain-text error, and a missing game as HTTP 404
with "Erreur : ... non trouvée !", so the words matter. No status: Network; 5xx without a known word: Network; anything else unknown:
ParseError. A well-formed JSON answer without `response.jeu` is NotFound.

`IsTransient`: Network, ThreadLimit, ApiClosed, TooManyUnrecognized, ParseError. A transient failure is never cached and never read as
"this game has no ScreenScraper data": the answer is per game, so that would drop ScreenScraper for every media slot of the game at once.
NotFound is a definitive answer and may be remembered. AuthFailed, SoftwareNameBlacklisted and DailyQuotaExceeded are definitive failures
retrying cannot fix; Cancelled is the user's choice. DailyQuotaExceeded switches ScreenScraper off for the rest of the run.

Metadata calls fail after 90 s with no bytes received (jeuInfos is routinely slow under load; 25 to 38 s has been seen for a successful
call); media downloads after 30 s. Redirects are not followed (the query carries credentials).

## Limits and the throttle

`ssuserInfos.php` gives `maxthreads`, `maxrequestspermin`, `maxrequestsperday`, `requeststoday` (and the failed-request counters, level,
download speed, favourite region); the numbers arrive as strings. `ScreenScraperThrottle` is configured from them and gives a permit
(`Acquire(cancel)`, RAII `Permit`) before each request: at most `maxthreads` (or the user's lower cap) in flight; at most
`requestsPerMinute` permits in any 60 seconds when the account reports one; a daily budget of `maxrequestsperday - requeststoday`, counted
here as permits are given, after which `Acquire` returns DailyQuotaExceeded instead of sending. `MarkDailyQuotaReached()` ends the budget
when the server says 430. The time comes from a `ScreenScraperClock` (`ScreenScraperSystemClock`, `ScreenScraperFakeClock` for tests).

## Credentials and what keeps them out of files and logs

- The developer id and password are not in the repository. `Tools/MakeDevCredentials.ps1` (asks for them hidden, prints nothing) writes
  `App/Src/Scraper/ScreenScraper/ScreenScraperDevCredentials.local.h` (XOR-hidden bytes; `*.local.h` is git-ignored), which
  `ScreenScraperDevCredentials.cpp` includes when it exists (`__has_include`). Without it `IsConfigured()` is false, every client call fails
  with AuthFailed without sending anything, and the rest of the program builds and works (LaunchBox, tests).
- The person's login lives in the login store (Windows Credential Manager) under `RetroTools_ScreenScraper_User`, the old tool's entry, via
  `ScreenScraperAccount`. The password is never logged or shown; the store's errors never contain it.
- A request URL holds all four values. They never appear in an error text: `ScreenScraperUrl::Redacted` strips `devid`, `devpassword`,
  `ssid` and `sspassword` (any case, anywhere in a text), and the client also replaces the credential values themselves (4 characters or
  more) in every failure text. The HTTP library does not put URLs into its errors either.
- URLs inside ScreenScraper's JSON carry the parameters too, so a parsed `ScreenScraperMediaEntry` has no URL. Download URLs are built at
  the moment of use (`BuildGameMediaUrl`, `MediaRequest`) and dropped after; show one only through `Redacted`.
- Tests use recognisable fake values and search every output for them.

## The raw store

`ScreenScraperRawStore` keeps each game answer as `<cache root>/ScreenScraperCache/Raw/<system id>/<game id>.json` (the old tool ignores
that folder), written atomically, so text metadata, videos and manuals can be read later without asking again. The ids may hold only
letters, digits, `_` and `-`. Before saving, `Scrub` walks the whole JSON document: every object member named `ssuser`, `serveurs` or
`header` (the account, the servers, and the request echo whose URL has the credentials) is dropped at any depth, and in every other
string and key the four credential parameters are removed. An unexpected field therefore cannot leak a credential. The result is compact
JSON; scrubbing twice changes nothing; text that is not JSON is never written. `GameInfo` returns the scrubbed text in `scrubbedJson`.

Size: one real answer measured 600 KB, mostly the `hacks` and `roms` lists of a popular game; most games are far smaller. Nothing planned
uses those two lists, so `Scrub` also drops the members `hacks` and `roms` of the game object (the value of `jeu`, and only that object); the
same members elsewhere in the document are kept.

## Tables

`ScreenScraperSystemMap`: game media type to ScreenScraper type string (`ss`, `sstitle`, `box-2D`, `box-2D-back`, `box-2D-side`,
`box-3D`, `box-texture`, `support-2D` (CartFront, Disc), `support-3D` (Cart3D, Disc3D), `support-texture`, `wheel` (ClearLogo; fallback
`wheel-hd`), `wheel-hd`, `wheel-carbon`, `wheel-steel`, `steamgrid`, `marquee`, `screenmarquee`, `screenmarqueesmall`, `fanart`, `flyer`,
`mixrbv1`, `mixrbv2`, `bezel-16-9`, `bezel-4-3`, `maps`); system media (`logo-monochrome`, `logo-svg`, `logo-monochrome-svg`, `wheel`,
`photo`, `controller`, `illustration`, `BoitierConsole3D` exactly so, `background`, `screenmarquee`); region codes `wor`, `us`, `eu`, `jp`;
region order: the configured regions, then World, NorthAmerica, Europe, Japan, then any other region. ScreenScraper's id of a system is
`ScreenScraperId` in `Systems.json`; there is no second table.

## Videos and manuals

The media type strings `video`, `video-normalized` and `manuel` map to `Video`, `VideoNormalized` and `Manual`. A manual is requested from `mediaManuelJeu.php`, the others from `mediaJeu.php`; the endpoint names follow the old tool and have not been checked against the live service (the trial with `RETRO_REAL_SCRAPE_FILES=1` in `RealScrapeTests` does). The files are streamed to disk and checked by their first bytes; see `VideosAndManuals.md`.

