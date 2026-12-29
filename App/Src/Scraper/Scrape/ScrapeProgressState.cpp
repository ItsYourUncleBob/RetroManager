#include "Scraper/Scrape/ScrapeProgressState.h"

namespace RetroManager
{

ScrapeProgressState::View ScrapeProgressState::Get() const
{
    std::lock_guard lock(m_mutex);
    View view = m_view;
    if (m_live != nullptr)
    {
        view.liveKnown = true;
        view.live = m_live->Live();
    }
    return view;
}

void ScrapeProgressState::SetScreenScraper(const ScrapeScreenScraperStatus& status)
{
    std::lock_guard lock(m_mutex);
    m_view.screenScraperKnown = true;
    m_view.screenScraper = status;
}

void ScrapeProgressState::OnStarted(std::size_t slots, std::size_t games)
{
    std::lock_guard lock(m_mutex);
    m_view.started = true;
    m_view.slotsTotal = slots;
    m_view.games = games;
    m_view.counts.slotsTotal = slots;
}

void ScrapeProgressState::OnSlotStarted(const std::string& systemId, const std::string& gameName, const std::string& slotName)
{
    (void)slotName;
    std::lock_guard lock(m_mutex);
    m_view.lastStarted = gameName.empty() ? "system images of " + systemId : gameName;
}

void ScrapeProgressState::OnSlotFinished(const ScrapeSlotResult& result, const ScrapeCounts& counts)
{
    std::lock_guard lock(m_mutex);
    m_view.counts = counts;
    m_view.lastFinished = result.isSystemSlot || result.gameName.empty() ? "system images of " + result.systemId : result.gameName;
}

void ScrapeProgressState::OnBytes(std::uint64_t totalBytes)
{
    std::lock_guard lock(m_mutex);
    m_view.bytes = totalBytes;
}

void ScrapeProgressState::OnFileBytes(std::uint64_t totalBytes)
{
    std::lock_guard lock(m_mutex);
    m_view.fileBytes = totalBytes;
}

void ScrapeProgressState::OnScreenScraperStatus(const ScrapeScreenScraperStatus& status)
{
    std::lock_guard lock(m_mutex);
    m_view.screenScraperKnown = true;
    m_view.screenScraper = status;
}

void ScrapeProgressState::OnScreenScraperLive(const ScreenScraperLiveSource* source)
{
    std::lock_guard lock(m_mutex);
    if (source != nullptr)
    {
        m_view.liveKnown = true;
        m_view.live = source->Live();
    }
    else if (m_live != nullptr)
    {
        // The run is ending: keep the last numbers, with nothing in flight.
        m_view.live = m_live->Live();
        m_view.live.inFlight = 0;
    }
    m_live = source;
}

void ScrapeProgressState::OnNote(const std::string& text)
{
    std::lock_guard lock(m_mutex);
    m_view.notes.push_back(text);
}

void ScrapeProgressState::OnFillProgress(const ScreenScraperCacheFillCounts& counts)
{
    std::lock_guard lock(m_mutex);
    m_view.isFill = true;
    m_view.fill = counts;
}

} // namespace RetroManager