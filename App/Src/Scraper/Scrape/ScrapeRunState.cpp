#include "Scraper/Scrape/ScrapeRunState.h"

#include <algorithm>
#include <tuple>

namespace RetroManager
{

void ScrapeRunState::DisableScreenScraper(const std::string& reason)
{
    ScrapeScreenScraperStatus status;
    {
        const std::scoped_lock lock(m_mutex);
        if (m_screenScraperOff.exchange(true))
            return;
        m_screenScraperOffReason = reason;
        m_status.enabled = false;
        m_status.disabledReason = reason;
        status = m_status;
        const std::string text = "ScreenScraper is switched off for the rest of this run: " + reason;
        if (m_noteSet.insert(text).second)
            m_notes.push_back(text);
    }
    if (m_sink != nullptr)
    {
        m_sink->OnNote("ScreenScraper is switched off for the rest of this run: " + reason);
        m_sink->OnScreenScraperStatus(status);
    }
}

std::string ScrapeRunState::ScreenScraperOffReason() const
{
    const std::scoped_lock lock(m_mutex);
    return m_screenScraperOffReason;
}

void ScrapeRunState::SetScreenScraperLimits(int maxThreads, int requestsPerMinute, long long dailyRemaining)
{
    ScrapeScreenScraperStatus status;
    {
        const std::scoped_lock lock(m_mutex);
        m_status.enabled = !m_screenScraperOff.load();
        m_status.maxThreads = maxThreads;
        m_status.requestsPerMinute = requestsPerMinute;
        m_status.dailyRemaining = dailyRemaining;
        status = m_status;
    }
    if (m_sink != nullptr)
        m_sink->OnScreenScraperStatus(status);
}

void ScrapeRunState::SetScreenScraperRemaining(long long dailyRemaining)
{
    const std::scoped_lock lock(m_mutex);
    m_status.dailyRemaining = dailyRemaining;
}

ScrapeScreenScraperStatus ScrapeRunState::ScreenScraperStatus() const
{
    const std::scoped_lock lock(m_mutex);
    return m_status;
}

void ScrapeRunState::SetWorkerThreads(int workers)
{
    ScrapeScreenScraperStatus status;
    {
        const std::scoped_lock lock(m_mutex);
        m_status.workerThreads = workers;
        status = m_status;
    }
    if (m_sink != nullptr)
        m_sink->OnScreenScraperStatus(status);
}

void ScrapeRunState::StartLive(ScreenScraperThrottle& throttle)
{
    throttle.ResetCounters();
    m_liveThrottle = &throttle;
    if (m_sink != nullptr)
        m_sink->OnScreenScraperLive(&throttle);
}

void ScrapeRunState::EndLive()
{
    if (m_liveThrottle == nullptr)
        return;
    const ScreenScraperLiveSource::Numbers numbers = m_liveThrottle->Live();
    {
        const std::scoped_lock lock(m_mutex);
        m_status.threadLimit = numbers.threadLimit;
        m_status.peakInFlight = numbers.peakInFlight;
        m_status.requestsMade = numbers.requestsMade;
        m_status.dailyRemaining = numbers.dailyRemaining;
    }
    m_liveThrottle = nullptr;
    if (m_sink != nullptr)
        m_sink->OnScreenScraperLive(nullptr);
}

void ScrapeRunState::SetTotals(std::size_t slots, std::size_t games)
{
    {
        const std::scoped_lock lock(m_mutex);
        m_counts.slotsTotal = slots;
    }
    if (m_sink != nullptr)
        m_sink->OnStarted(slots, games);
}

void ScrapeRunState::CountHttp()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.httpRequests;
}

void ScrapeRunState::CountGameInfo()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.screenScraperGameInfoRequests;
}

void ScrapeRunState::CountSystemList()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.screenScraperSystemListRequests;
}

void ScrapeRunState::CountPeek()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.peeks;
}

void ScrapeRunState::CountDownload(bool screenScraper, std::uint64_t bytes)
{
    const std::scoped_lock lock(m_mutex);
    if (screenScraper)
        ++m_counts.screenScraperDownloads;
    else
        ++m_counts.launchBoxDownloads;
    m_counts.bytesDownloaded += bytes;
}

void ScrapeRunState::CountReceived(std::uint64_t bytes)
{
    std::uint64_t total = 0;
    {
        const std::scoped_lock lock(m_mutex);
        m_received += bytes;
        total = m_received;
    }
    if (m_sink != nullptr)
        m_sink->OnBytes(total);
}

void ScrapeRunState::CountFileReceived(std::uint64_t bytes)
{
    std::uint64_t total = 0;
    {
        const std::scoped_lock lock(m_mutex);
        m_fileReceived += bytes;
        total = m_fileReceived;
    }
    if (m_sink != nullptr)
        m_sink->OnFileBytes(total);
}

void ScrapeRunState::CountFileDownload(MediaKind kind, std::uint64_t bytes)
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.screenScraperDownloads;
    if (kind == MediaKind::Video)
    {
        ++m_counts.videosDownloaded;
        m_counts.videoBytes += bytes;
    }
    else
    {
        ++m_counts.manualsDownloaded;
        m_counts.manualBytes += bytes;
    }
}

void ScrapeRunState::CountFileOverLimit()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.filesOverLimit;
}

void ScrapeRunState::CountStaleRemoved(int count)
{
    const std::scoped_lock lock(m_mutex);
    m_counts.staleRecordsRemoved += static_cast<std::size_t>(count);
}

void ScrapeRunState::CountNewRecord()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.newRecords;
}

void ScrapeRunState::CountFileWritten()
{
    const std::scoped_lock lock(m_mutex);
    ++m_counts.filesWritten;
}

ScrapeCounts ScrapeRunState::Counts() const
{
    const std::scoped_lock lock(m_mutex);
    return m_counts;
}

void ScrapeRunState::Note(const std::string& text)
{
    {
        const std::scoped_lock lock(m_mutex);
        if (!m_noteSet.insert(text).second)
            return;
        m_notes.push_back(text);
    }
    if (m_sink != nullptr)
        m_sink->OnNote(text);
}

void ScrapeRunState::AddResult(ScrapeSlotResult result)
{
    ScrapeCounts counts;
    {
        const std::scoped_lock lock(m_mutex);
        ++m_counts.slotsDone;
        switch (result.outcome)
        {
        case ScrapeOutcome::Downloaded:
        case ScrapeOutcome::SystemImage:
            ++m_counts.downloaded;
            break;
        case ScrapeOutcome::FromCache: ++m_counts.fromCache; break;
        case ScrapeOutcome::Seeded: ++m_counts.seeded; break;
        case ScrapeOutcome::StaticFile: ++m_counts.staticFile; break;
        case ScrapeOutcome::SystemMedia: ++m_counts.systemMedia; break;
        case ScrapeOutcome::NotFound: ++m_counts.notFound; break;
        case ScrapeOutcome::Failed: ++m_counts.failed; break;
        case ScrapeOutcome::Skipped: ++m_counts.skipped; break;
        case ScrapeOutcome::Unchanged: ++m_counts.unchanged; break;
        case ScrapeOutcome::Kept: ++m_counts.kept; break;
        case ScrapeOutcome::Cleared: ++m_counts.cleared; break;
        case ScrapeOutcome::Pixelcade: ++m_counts.pixelcade; break;
        }
        counts = m_counts;
        m_results.push_back(result);
    }
    if (m_sink != nullptr)
        m_sink->OnSlotFinished(result, counts);
}

void ScrapeRunState::AddAlternative(const MediaRecord& record)
{
    {
        const std::scoped_lock lock(m_mutex);
        m_alternatives.push_back(record);
        ++m_counts.alternativesAdded;
    }
    if (m_sink != nullptr)
        m_sink->OnAlternativeAdded(record);
}

void ScrapeRunState::AddPixelcadeReview(const PixelcadeReviewEntry& entry)
{
    const std::scoped_lock lock(m_mutex);
    if (!m_pixelcadeReviewKeys.insert(entry.gameId.ToString() + "\n" + entry.slotId.ToString()).second)
        return;
    m_pixelcadeReview.push_back(entry);
    ++m_counts.pixelcadeToReview;
}

void ScrapeRunState::LearnGameId(const ScrapeLearnedGameId& learned)
{
    const std::scoped_lock lock(m_mutex);
    if (m_learnedKeys.insert(learned.gameId.ToString()).second)
        m_learned.push_back(learned);
}

bool ScrapeRunState::Before(const ScrapeNotGame& a, const ScrapeNotGame& b)
{
    return std::tie(a.systemId, a.gameName) < std::tie(b.systemId, b.gameName);
}

void ScrapeRunState::AddNotGame(const std::string& systemId, const GenericData::UniqueId& gameId, const std::string& gameName)
{
    const std::scoped_lock lock(m_mutex);
    if (m_notGameKeys.insert(gameId.ToString()).second)
        m_notGames.push_back(ScrapeNotGame{gameId, systemId, gameName});
}

void ScrapeRunState::SlotStarted(const std::string& systemId, const std::string& gameName, const std::string& slotName)
{
    if (m_sink != nullptr)
        m_sink->OnSlotStarted(systemId, gameName, slotName);
}

ScrapeRunResult ScrapeRunState::Finish(bool cancelled, double seconds)
{
    const std::scoped_lock lock(m_mutex);
    ScrapeRunResult run;
    run.slots = std::move(m_results);
    run.learnedIds = std::move(m_learned);
    // Workers note them in the order the answers arrive: sorted, the report reads the same for the same run.
    run.notGames = std::move(m_notGames);
    std::sort(run.notGames.begin(), run.notGames.end(), &ScrapeRunState::Before);
    run.alternatives = std::move(m_alternatives);
    run.pixelcadeReview = std::move(m_pixelcadeReview);
    run.counts = m_counts;
    run.screenScraper = m_status;
    run.screenScraper.enabled = !m_screenScraperOff.load() && m_status.enabled;
    run.screenScraper.disabledReason = m_screenScraperOffReason;
    run.cancelled = cancelled;
    run.notes = m_notes;
    run.seconds = seconds;
    return run;
}

} // namespace RetroManager
