#include "Scraper/Metadata/MetadataProgressText.h"

#include <format>

#include "Scraper/Scrape/ScrapeProgressText.h"

namespace RetroManager
{

std::string MetadataProgressText::Label(const MetadataProgress::View& view)
{
    ScrapeProgressState::View shown;
    shown.screenScraperKnown = view.screenScraperKnown;
    shown.screenScraper = view.screenScraper;
    const std::string screenScraper = ScrapeProgressText::ScreenScraper(shown);

    std::string text;
    if (!view.started)
        text = "Starting";
    else
    {
        const MetadataRunCounts& c = view.counts;
        text = std::format("Metadata: {} of {} games", c.done, c.games);
        if (!view.lastGame.empty())
            text += " | last: " + view.lastGame;
        text += std::format(" | {} with text, {} nothing found, {} failed", c.found, c.notFound, c.failed);
        if (c.allUser != 0)
            text += std::format(", {} all yours", c.allUser);
        text += std::format(" | {} fields found", c.fieldsPlanned);
        if (c.requests != 0)
            text += std::format(" | {} ScreenScraper request{}", c.requests, c.requests == 1 ? "" : "s");
    }
    if (!screenScraper.empty())
        text += " | " + screenScraper;
    return text;
}

float MetadataProgressText::Fraction(const MetadataProgress::View& view)
{
    if (!view.started || view.counts.games == 0)
        return -1.0f;
    return static_cast<float>(static_cast<double>(view.counts.done) / static_cast<double>(view.counts.games));
}

} // namespace RetroManager
