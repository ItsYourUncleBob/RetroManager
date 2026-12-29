#include "Scraper/Metadata/MetadataProgress.h"

namespace RetroManager
{

MetadataProgress::View MetadataProgress::Get() const
{
    const std::scoped_lock lock(m_mutex);
    return m_view;
}

void MetadataProgress::SetScreenScraper(const ScrapeScreenScraperStatus& status)
{
    const std::scoped_lock lock(m_mutex);
    m_view.screenScraper = status;
    m_view.screenScraperKnown = true;
}

void MetadataProgress::OnStarted(std::size_t slots, std::size_t games)
{
    (void)slots;
    const std::scoped_lock lock(m_mutex);
    m_view.started = true;
    m_view.counts.games = games;
}

void MetadataProgress::OnScreenScraperStatus(const ScrapeScreenScraperStatus& status)
{
    SetScreenScraper(status);
}

void MetadataProgress::OnNote(const std::string& text)
{
    const std::scoped_lock lock(m_mutex);
    m_view.notes.push_back(text);
}

void MetadataProgress::OnMetadataProgress(const MetadataRunCounts& counts, const std::string& lastGame)
{
    const std::scoped_lock lock(m_mutex);
    m_view.counts = counts;
    m_view.lastGame = lastGame;
}

} // namespace RetroManager
