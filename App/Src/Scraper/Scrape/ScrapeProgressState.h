#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "Scraper/Scrape/ScreenScraperCacheFill.h"

namespace RetroManager
{

// The sink of a scrape or a cache fill that the progress dialog reads: the workers store numbers under a short lock (nothing else), the
// main thread takes a copy with Get whenever it wants to show them (Get also reads the live ScreenScraper numbers from the throttle, which
// takes its own short lock; the throttle never calls back here, so the two locks cannot deadlock). Every method of the sink may be called from any worker thread.
class ScrapeProgressState : public ScreenScraperCacheFillSink
{
public:
    // A copy of everything the sink holds.
    struct View
    {
        // OnStarted was called.
        bool started = false;
        std::size_t slotsTotal = 0;
        std::size_t games = 0;
        ScrapeCounts counts;
        // The game (or "system images of snes") whose slot finished last, and the one a worker started last.
        std::string lastFinished;
        std::string lastStarted;
        std::uint64_t bytes = 0;
        // The bytes of videos and manuals so far (shown apart from the pictures).
        std::uint64_t fileBytes = 0;
        // ScreenScraper's limits or the reason it was switched off; known once the run reported it.
        bool screenScraperKnown = false;
        ScrapeScreenScraperStatus screenScraper;
        // How busy ScreenScraper is: read from the throttle when Get is called while the run is on, the last copy after it. Valid when
        // `liveKnown`.
        bool liveKnown = false;
        ScreenScraperLiveSource::Numbers live;
        // The cache fill's own counts (valid when `isFill`).
        bool isFill = false;
        ScreenScraperCacheFillCounts fill;
        // The notes of the run, in the order they came.
        std::vector<std::string> notes;
    };

    [[nodiscard]] View Get() const;

    // The ScreenScraper status before the run starts (the services were connected): the limits, or why it is off.
    void SetScreenScraper(const ScrapeScreenScraperStatus& status);

    void OnStarted(std::size_t slots, std::size_t games) override;
    void OnSlotStarted(const std::string& systemId, const std::string& gameName, const std::string& slotName) override;
    void OnSlotFinished(const ScrapeSlotResult& result, const ScrapeCounts& counts) override;
    void OnBytes(std::uint64_t totalBytes) override;
    void OnFileBytes(std::uint64_t totalBytes) override;
    void OnScreenScraperStatus(const ScrapeScreenScraperStatus& status) override;
    void OnScreenScraperLive(const ScreenScraperLiveSource* source) override;
    void OnNote(const std::string& text) override;
    void OnFillProgress(const ScreenScraperCacheFillCounts& counts) override;

private:
    mutable std::mutex m_mutex;
    View m_view;
    // Valid only between OnScreenScraperLive(source) and OnScreenScraperLive(nullptr); read and changed under m_mutex.
    const ScreenScraperLiveSource* m_live = nullptr;
};

} // namespace RetroManager