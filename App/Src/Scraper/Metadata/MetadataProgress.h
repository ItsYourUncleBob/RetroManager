#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "Scraper/Metadata/MetadataRunSink.h"

namespace RetroManager
{

// The sink the progress dialog reads: workers store numbers under a short lock, the main thread takes a copy with Get.
class MetadataProgress : public MetadataRunSink
{
public:
    struct View
    {
        bool started = false;
        MetadataRunCounts counts;
        std::string lastGame;
        ScrapeScreenScraperStatus screenScraper;
        bool screenScraperKnown = false;
        std::vector<std::string> notes;
    };

    [[nodiscard]] View Get() const;
    // The ScreenScraper status before the run starts (the services were connected).
    void SetScreenScraper(const ScrapeScreenScraperStatus& status);

    void OnStarted(std::size_t slots, std::size_t games) override;
    void OnScreenScraperStatus(const ScrapeScreenScraperStatus& status) override;
    void OnNote(const std::string& text) override;
    void OnMetadataProgress(const MetadataRunCounts& counts, const std::string& lastGame) override;

private:
    mutable std::mutex m_mutex;
    View m_view;
};

} // namespace RetroManager
