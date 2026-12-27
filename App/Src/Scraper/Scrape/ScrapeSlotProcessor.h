#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Scraper/LaunchBox/LaunchBoxResolver.h"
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
// that is already in the cache (same URL or CRC on the platform) or downloads wins. With a preferred size the candidates of both sources are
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
        ScrapeRunState* state = nullptr;
        ScrapeEngineOptions options;
    };

    explicit ScrapeSlotProcessor(const Services& services);

    void RunGameSlot(const ScrapeSystemWork& system, const ScrapeGameWork& game, const ScrapeSlot& slot);
    void RunSystemSlot(const ScrapeSystemWork& system, const ScrapeSlot& slot);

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
    };

    ScrapeSlotResult NewResult(const GameContext& context) const;

    Step ResolveGameMedia(const GameContext& context, const ScrapeCandidate& candidate, int level, Found& found, std::vector<std::string>& failures);
    Step ResolveStaticFile(const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures) const;
    // The system's own image, from the cache or from ScreenScraper's system list; `emit` is true for the one that has to report the new image.
    Step ResolveSystemImage(const ScrapeSystemWork& system, const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures);

    // `ranked`: best first (a download that fails goes on to the next); else in the order of the LaunchBox file (a dimension search ranks them itself).
    void GatherLaunchBox(const GameContext& context, const ScrapeCandidate& candidate, bool ranked, std::vector<Pick>& picks, std::vector<std::string>& failures);
    void GatherScreenScraper(const GameContext& context, const ScrapeCandidate& candidate, std::vector<Pick>& picks, std::vector<std::string>& failures);
    // The pick of the list that is already in the cache or can be downloaded, in the given order.
    Step TryPicks(const GameContext& context, const ScrapeCandidate& candidate, const std::vector<Pick>& picks, Found& found, std::vector<std::string>& failures);
    Step TryPick(const GameContext& context, const ScrapeCandidate& candidate, const Pick& pick, Found& found, std::vector<std::string>& failures);
    Step DimensionSearch(const GameContext& context, const ScrapeCandidate& candidate, Found& found, std::vector<std::string>& failures);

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
