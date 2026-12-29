#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Scrape/ScrapeCacheAccess.h"
#include "Scraper/Scrape/ScrapeDownloader.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/Scrape/ScreenScraperGameCatalog.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"

namespace RetroManager
{

// Fills one slot (plan 7.3, 7.4, 7.5): walks the chain of candidates lazily, level 0 first, and stops at the first that gives an image. For
// a game media candidate: the cache seed (level 0 only), then the sources in order; a source gives its candidates best first, the first
// that is already in the cache (same URL or CRC on the platform) or downloads wins. A slot with a `mismatchReason` (its node no longer fits the
// configuration) is kept as it is, with outcome `Kept`, when a record is pinned for it or an allowed source could not be asked; it is `Cleared` (its node
// removed) when every allowed source answered that it has no image; a found image replaces the node. With a preferred size the candidates of both sources are
// measured first and ranked (ScrapeDimensionRanker). The finished slot goes to ScrapeRunState::AddResult. Any number of threads may call it.
class ScrapeSlotProcessor
{
public:
    struct Services
    {
        ScrapeCacheAccess* cache = nullptr;
        ScrapeDownloader* downloader = nullptr;
        // Null: ScreenScraper is off for the whole run.
        ScreenScraperGameCatalog* catalog = nullptr;
        const ScreenScraperClient* screenScraper = nullptr;
        // Null: LaunchBox is off for the whole run.
        const LaunchBoxResolver* launchBox = nullptr;
        // The marquee files of the run (read once before the first slot); null when no slot of the run asks Pixelcade.
        const PixelcadeIndex* pixelcade = nullptr;
        ScrapeRunState* state = nullptr;
        ScrapeEngineOptions options;
        // The largest video or manual to download, in bytes (ScrapeSnapshot::maxFileBytes); 0: no limit.
        std::uint64_t maxFileBytes = 0;
    };

    explicit ScrapeSlotProcessor(const Services& services);

    void RunGameSlot(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot);
    void RunSystemSlot(const ScrapeSystemWork& system, const ScrapeSlot& slot);

    // Re-evaluate Best Matches (a slot of a snapshot made with Purpose::Reevaluate): a slot filled by a fallback tries its primary again the
    // normal way; the others rank the candidates again with what the cache knows (no peeks: a candidate whose size nobody has measured ranks
    // last), unless a record is pinned for the slot. A pick that is still the best, or a slot that finds nothing better, is `Unchanged`, `NotFound`
    // or `Failed` with no node to replace; a better pick is a result like a scrape's whose staleNodeId is the node to replace.
    void RunReevaluateSlot(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot);
    // Fetch alternatives (Purpose::Alternatives): for every media type of the slot's chain, every candidate the sources offer (at most
    // options.maxAlternativesPerTypeAndSource per type and source) goes into the cache unless the cache has it for this game and type already
    // (an image the cache holds for another game is copied into this game's folder). Each new record is reported through
    // ScrapeRunState::AddAlternative. The project is not touched: the slot's result is `Unchanged` (or `Failed` when nothing could be fetched).
    void FetchGameAlternatives(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot);
    void FetchSystemAlternatives(const ScrapeSystemWork& system, const ScrapeSlot& slot);

private:
    // The game a slot is for.
    struct GameContext
    {
        const ScrapeSystemWork* system = nullptr;
        const ScrapeGameWork* game = nullptr;
        const ScrapeSlot* slot = nullptr;
    };

    // One image a source offers.
    struct Pick
    {
        MediaSource source = MediaSource::LaunchBox;
        // LaunchBox: the download URL (also the stored source URL). ScreenScraper: empty (the URL is built when it is used).
        std::string url;
        std::string crc;
        std::string md5;
        std::string sha1;
        std::string region;
        // ScreenScraper only: what the URL is made of.
        std::string typeString;
        std::string support;
        std::string format;
        std::string screenScraperSystemId;
        std::string screenScraperGameId;
        // The size when known (cache or peek), else 0.
        int width = 0;
        int height = 0;
        // ScreenScraper only: the size of the file the answer states (a video or manual), else 0.
        std::uint64_t size = 0;
    };

    enum class Step
    {
        Found,
        Missing,
        Cancelled
    };

    struct Found
    {
        ScrapeOutcome outcome = ScrapeOutcome::Downloaded;
        MediaRecord record;
        bool hasRecord = false;
        // The record was made by this step (downloaded, or copied into the game's folder), not found in the cache as it was.
        bool created = false;
    };

    ScrapeSlotResult NewResult(const GameContext& context) const;

    Step ResolveGameMedia(const GameContext& context, const ScrapeCandidate& candidate, int level, Found& found, std::vector<std::string>& failures);
    Step ResolveStaticFile(const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures) const;
    // A `PixelcadeOnly` level (plan 5.7): the marquee file of the game in the index. A confident match is `Found` (outcome Pixelcade: a record of source
    // Pixelcade whose location is the file where it is; nothing is copied or cached). A questionable match is `Missing`, and listed for review. No
    // match, or a system without a Pixelcade id, is `Missing` with a definitive failure text; a folder that is not set or not there is `Missing` with a
    // failure that says the source could not be asked.
    Step ResolvePixelcade(const GameContext& context, const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures) const;
    // The system's own image, from the cache or from ScreenScraper's system list; `emit` is true for the one that has to report the new image.
    Step ResolveSystemImage(const ScrapeSystemWork& system, const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures);

    // `ranked`: best first (a download that fails goes on to the next); else in the order of the LaunchBox file (a dimension search ranks them itself).
    void GatherLaunchBox(const GameContext& context, const ScrapeCandidate& candidate, bool ranked, std::vector<Pick>& picks, std::vector<std::string>& failures);
    void GatherScreenScraper(const GameContext& context, const ScrapeCandidate& candidate, std::vector<Pick>& picks, std::vector<std::string>& failures);
    // The pick of the list that is already in the cache or can be downloaded, in the given order.
    Step TryPicks(const GameContext& context, const ScrapeCandidate& candidate, const std::vector<Pick>& picks, Found& found, std::vector<std::string>& failures);
    Step TryPick(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick, Found& found, std::vector<std::string>& failures);
    // A pick of a video or manual (MediaKinds): streamed into the cache folder of the game, checked by its first bytes, recorded with no size in pixels. A file over the
    // limit of the run is skipped (a note, `filesOverLimit`), the slot then counts as not found.
    Step DownloadFile(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick, Found& found, std::vector<std::string>& failures);
    // The file of a record that is in the cache for another game or type, copied (never read whole) to this game's folder with its own record.
    bool CopyHitFile(const GameContext& context, const ScrapeCandidate& candidate, const MediaRecord& hit, const std::filesystem::path& from, Found& found);
    Step DimensionSearch(const GameContext& context, const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures);
    // The candidates of a dimension search, their sizes (the cache's, and when `peek` the first bytes of the file) and their order, best first.
    // Found: `picks` and `order` are filled (order holds indices into picks); Missing: there is no candidate.
    Step RankedPicks(const GameContext& context, const ScrapeCandidate& candidate, bool peek, std::vector<Pick>& picks, std::vector<std::size_t>& order,
                     std::vector<std::string>& failures);
    // The download of one image of the system's media list into the cache (or the record the cache has for the same CRC). `stop`: the loop over
    // the candidates should end (the cache folder cannot be written, ScreenScraper was switched off).
    Step DownloadSystemImage(const ScrapeSystemWork& system, SystemImageMediaType type, const std::string& screenScraperSystemId,
                             const ScreenScraperMediaEntry& media, Found& found, std::vector<std::string>& failures, bool& stop);
    // The same picture: same source URL or same CRC (an empty value never matches).
    static bool SamePicture(std::string_view urlA, std::string_view crcA, std::string_view urlB, std::string_view crcB);
    void Finish(ScrapeSlotResult result, ScrapeOutcome outcome, const std::string& failure = {});
    // The end of a slot whose image no longer fits the configuration and for which no source gave an image: Cleared when the answers were definitive,
    // else Kept.
    void FinishMismatched(ScrapeSlotResult result, const ScrapeSlot& slot, const std::vector<std::string>& failures);

    MediaRecord NewRecord(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick) const;
    void LearnId(const GameContext& context, const ScreenScraperAnswer& answer) const;
    void NoteFailure(std::vector<std::string>& failures, const std::string& text) const;

    Services m_services;
    std::mutex m_systemImageMutex;
    // (system, type) -> the image of the system the run has, or has not found.
    std::map<std::string, std::optional<MediaRecord>> m_systemImages;
    std::set<std::string> m_systemImagesReported;
};

} // namespace RetroManager
