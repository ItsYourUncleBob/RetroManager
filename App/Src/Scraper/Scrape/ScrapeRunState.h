#pragma once

#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "Scraper/Media/MediaKinds.h"
#include "Scraper/Scrape/ScrapeProgressSink.h"
#include "Scraper/Scrape/ScrapeResult.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

namespace RetroManager
{

// What the parts of one run share: the cancel flag, the results, the counts, the notes and the ScreenScraper switch. Every method may be
// called from any worker thread. Nothing here touches the model or the cache.
class ScrapeRunState
{
public:
    ScrapeRunState(const std::atomic<bool>& cancel, ScrapeProgressSink* sink) : m_cancel(cancel), m_sink(sink) {}
    ScrapeRunState(const ScrapeRunState&) = delete;
    ScrapeRunState& operator=(const ScrapeRunState&) = delete;

    const std::atomic<bool>& CancelFlag() const { return m_cancel; }
    bool Cancelled() const { return m_cancel.load(); }
    ScrapeProgressSink* Sink() const { return m_sink; }

    // --- ScreenScraper ---
    // Once off, off for the rest of the run; the reason is reported once to the sink and the notes.
    void DisableScreenScraper(const std::string& reason);
    [[nodiscard]] bool ScreenScraperEnabled() const { return !m_screenScraperOff.load(); }
    [[nodiscard]] std::string ScreenScraperOffReason() const;
    void SetScreenScraperLimits(int maxThreads, int requestsPerMinute, long long dailyRemaining);
    void SetScreenScraperRemaining(long long dailyRemaining);
    [[nodiscard]] ScrapeScreenScraperStatus ScreenScraperStatus() const;
    // The slot workers a scrape starts; reported to the sink with the status.
    void SetWorkerThreads(int workers);
    // The run starts to use the throttle: its counters start from 0 and the sink may read it live (OnScreenScraperLive).
    void StartLive(ScreenScraperThrottle& throttle);
    // The run ends its use of the throttle: the peak, the requests made, the limit and the day's remainder go into the status and the sink
    // gets null. Does nothing when StartLive was not called. Call it before Finish.
    void EndLive();

    // --- counts ---
    void SetTotals(std::size_t slots, std::size_t games);
    void CountHttp();
    void CountGameInfo();
    void CountSystemList();
    void CountPeek();
    void CountDownload(bool screenScraper, std::uint64_t bytes);
    void CountReceived(std::uint64_t bytes);
    // Bytes of a video or manual that came while it is still coming (reported to the sink as OnFileBytes); a file that is then finished is counted with CountFileDownload.
    void CountFileReceived(std::uint64_t bytes);
    void CountFileDownload(MediaKind kind, std::uint64_t bytes);
    void CountFileOverLimit();
    void CountStaleRemoved(int count);
    void CountNewRecord();
    void CountFileWritten();
    [[nodiscard]] ScrapeCounts Counts() const;

    // --- notes, results ---
    // A note for the report; the same text is kept once.
    void Note(const std::string& text);
    void AddResult(ScrapeSlotResult result);
    // A fetch of alternatives added a record to the cache: kept for the result and reported to the sink.
    void AddAlternative(const MediaRecord& record);
    // A questionable Pixelcade match: kept for the result (one per game and slot); counted as "to review".
    void AddPixelcadeReview(const PixelcadeReviewEntry& entry);
    // The id learned for a game; the first one wins (a game is learned once per run).
    void LearnGameId(const ScrapeLearnedGameId& learned);
    // A game ScreenScraper marks as not a game; kept once per game.
    void AddNotGame(const std::string& systemId, const GenericData::UniqueId& gameId, const std::string& gameName);
    void SlotStarted(const std::string& systemId, const std::string& gameName, const std::string& slotName);

    // The finished run: the results so far, the learned ids, the counts and the notes.
    [[nodiscard]] ScrapeRunResult Finish(bool cancelled, double seconds);

private:
    // By system, then game name.
    static bool Before(const ScrapeNotGame& a, const ScrapeNotGame& b);

    const std::atomic<bool>& m_cancel;
    ScrapeProgressSink* m_sink;
    std::atomic<bool> m_screenScraperOff{false};
    ScreenScraperThrottle* m_liveThrottle = nullptr;
    mutable std::mutex m_mutex;
    std::string m_screenScraperOffReason;
    ScrapeScreenScraperStatus m_status;
    ScrapeCounts m_counts;
    std::vector<ScrapeSlotResult> m_results;
    std::vector<MediaRecord> m_alternatives;
    std::vector<PixelcadeReviewEntry> m_pixelcadeReview;
    std::set<std::string> m_pixelcadeReviewKeys;
    std::vector<ScrapeLearnedGameId> m_learned;
    std::set<std::string> m_learnedKeys;
    std::vector<ScrapeNotGame> m_notGames;
    std::set<std::string> m_notGameKeys;
    std::vector<std::string> m_notes;
    std::set<std::string> m_noteSet;
    std::uint64_t m_received = 0;
    std::uint64_t m_fileReceived = 0;
};

} // namespace RetroManager
