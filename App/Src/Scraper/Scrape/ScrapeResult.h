#pragma once

#include <string>
#include <vector>

#include "Data/RetroEnums.h"
#include "Scraper/Cache/MediaRecord.h"
#include "Scraper/Pixelcade/PixelcadeReviewEntry.h"
#include "UniqueId.h"

namespace RetroManager
{

// How one slot ended.
enum class ScrapeOutcome
{
    // A file was downloaded now (a new cache record).
    Downloaded,
    // The cache already held the image under the URL or CRC (possibly of another game: then copied into this game's folder).
    FromCache,
    // The cache held a verified file of this game and type (no source was asked).
    Seeded,
    // A StaticFileFallback supplied the image (a local file used in place).
    StaticFile,
    // A fallback level was satisfied by the system's own image (the game gets no media node of its own).
    SystemMedia,
    // A system's own image was downloaded or found in the cache.
    SystemImage,
    // No candidate has the image (a definitive answer).
    NotFound,
    // An error stopped the slot (the failure text says which).
    Failed,
    // Not run (cancelled).
    Skipped,
    // Re-evaluate Best Matches: the slot's current image is still the best; nothing is to be changed (appended: never reorder).
    Unchanged,
    // A slot whose image no longer fits the configuration was left as it is: the user pinned a record for it, or a source the configuration allows could
    // not be asked (appended).
    Kept,
    // A slot whose image no longer fits the configuration, and every source the configuration allows answered that it has no image: the slot's node is
    // removed (the result's staleNodeId names it); the cache keeps the old record and file (appended).
    Cleared,
    // A Pixelcade marquee matched with confidence (score 0.85 or more) supplied the image: the record has source Pixelcade and the absolute path of the file
    // where it is (nothing is copied into the cache and no cache record is made) (appended).
    Pixelcade
};

[[nodiscard]] const char* ScrapeOutcomeName(ScrapeOutcome outcome);

// The result of one slot. The engine makes these on its worker threads; the applier reads them on the main thread.
struct ScrapeSlotResult
{
    ScrapeOutcome outcome = ScrapeOutcome::Skipped;

    std::string systemId;
    // The RetroGame; null for a system image.
    GenericData::UniqueId gameId;
    std::string gameName;
    // The name of the game's cache records and folder, and whether the game's ScraperGame still has to be given it.
    std::string cacheName;
    bool cacheNameIsNew = false;
    // The slot's configuration id (the ConfigRef of the node), its name, and the stale node it replaces.
    GenericData::UniqueId slotId;
    std::string slotName;
    GenericData::UniqueId staleNodeId;
    bool isSystemSlot = false;
    // What the slot asks for: the media type enum name of its level 0 ("BoxFront", "SystemLogo").
    std::string typeName;

    // The level of the chain that won (0 is the slot itself); -1 when none.
    int level = -1;
    // Downloaded, FromCache, Seeded, SystemImage: the cache record the node mirrors; StaticFile: a record with source Local and the absolute path; Pixelcade:
    // a record with source Pixelcade and the absolute path (it is in no cache).
    bool hasRecord = false;
    MediaRecord record;
    // A scrape of a slot whose node no longer fit the configuration: why (SlotConfigMatch's text). With a record the node is replaced; when the allowed
    // sources have no image the node is removed (Cleared, `staleNodeId` stays); when they could not be asked, or a record is pinned, the old image is
    // kept (`keptOldImage`, and `staleNodeId` is cleared so that the applier leaves it).
    std::string mismatchReason;
    bool keptOldImage = false;
    // Why the slot failed or was skipped; never holds a credential or an unredacted ScreenScraper URL.
    std::string failure;

    // What the node made from this result gets as HasAlternatives: the rule of the Media tab's icon (AlternativeSlotCheck), worked out by the run once all
    // its slots were done (ScrapeAlternativesPass), over the media cache, ScreenScraper's stored answers and LaunchBox's index. `alternativesKnown` is false
    // for a result that makes no node, for a local or Pixelcade picture (it has no alternatives to offer), and for a result of a run that does not work it
    // out (the applier then leaves the node's flag as it is).
    bool alternativesKnown = false;
    bool hasAlternatives = false;
};

// What the run learned about a game other than media.
struct ScrapeLearnedGameId
{
    GenericData::UniqueId gameId;
    std::string systemId;
    std::string gameName;
    std::string cacheName;
    bool cacheNameIsNew = false;
    std::string screenScraperGameId;
};

// A game whose ScreenScraper answer says it is not a game. Reported only: nothing is changed because of it.
struct ScrapeNotGame
{
    GenericData::UniqueId gameId;
    std::string systemId;
    std::string gameName;
};

// Counts of a run, by outcome and by request kind. Plain numbers (a copy is a snapshot).
struct ScrapeCounts
{
    std::size_t slotsTotal = 0;
    std::size_t slotsDone = 0;
    std::size_t downloaded = 0;
    std::size_t fromCache = 0;
    std::size_t seeded = 0;
    std::size_t staticFile = 0;
    std::size_t systemMedia = 0;
    std::size_t notFound = 0;
    std::size_t failed = 0;
    std::size_t skipped = 0;
    std::size_t unchanged = 0;
    std::size_t kept = 0;
    std::size_t cleared = 0;
    // Slots filled by a confident Pixelcade match, and questionable matches listed for review (ScrapeRunResult::pixelcadeReview).
    std::size_t pixelcade = 0;
    std::size_t pixelcadeToReview = 0;
    // A fetch of alternatives: the records it added to the cache.
    std::size_t alternativesAdded = 0;

    std::size_t httpRequests = 0;
    std::size_t screenScraperGameInfoRequests = 0;
    std::size_t screenScraperSystemListRequests = 0;
    std::size_t screenScraperDownloads = 0;
    std::size_t launchBoxDownloads = 0;
    std::size_t peeks = 0;
    // Bytes of pictures; videos and manuals are counted apart (they are large): `bytesDownloaded` holds the pictures only.
    std::uint64_t bytesDownloaded = 0;
    std::size_t videosDownloaded = 0;
    std::size_t manualsDownloaded = 0;
    std::uint64_t videoBytes = 0;
    std::uint64_t manualBytes = 0;
    // Videos and manuals not downloaded because they are larger than ScraperConfig.MaxVideoOrManualMegabytes.
    std::size_t filesOverLimit = 0;
    std::size_t newRecords = 0;
    std::size_t filesWritten = 0;
    std::size_t staleRecordsRemoved = 0;
};

// The ScreenScraper limits as the run knows them.
struct ScrapeScreenScraperStatus
{
    bool enabled = false;
    // Why it is off (empty when on).
    std::string disabledReason;
    int maxThreads = 0;
    int requestsPerMinute = 0;
    long long dailyRemaining = -1;
    // The number of simultaneous requests allowed (the account's maxThreads, or the lower cap of the user); 0: not known.
    int threadLimit = 0;
    // At the end of the run: the most requests in flight at once, and the ScreenScraper requests made (permits given).
    int peakInFlight = 0;
    long long requestsMade = 0;
    // The slot workers the scrape started (they bound the requests); 0: not a scrape, or not started.
    int workerThreads = 0;
};

// Everything a finished run hands to the applier and the report.
struct ScrapeRunResult
{
    std::vector<ScrapeSlotResult> slots;
    std::vector<ScrapeLearnedGameId> learnedIds;
    // The games of the run marked as not a game, by system and name.
    std::vector<ScrapeNotGame> notGames;
    ScrapeCounts counts;
    ScrapeScreenScraperStatus screenScraper;
    bool cancelled = false;
    // A fetch of alternatives: the records it added to the cache, in the order they arrived (with their ids).
    std::vector<MediaRecord> alternatives;
    // The questionable Pixelcade matches of the run, one per slot, in the order they were found. They are never applied.
    std::vector<PixelcadeReviewEntry> pixelcadeReview;
    // Notes for the report (ScreenScraper switched off, LaunchBox missing, a referenced file that is missing, ...).
    std::vector<std::string> notes;
    double seconds = 0.0;
};

} // namespace RetroManager
