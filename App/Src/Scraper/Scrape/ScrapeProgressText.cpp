#include "Scraper/Scrape/ScrapeProgressText.h"

#include <format>

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

std::string ScrapeProgressText::ScreenScraper(const ScrapeProgressState::View& view)
{
    if (!view.screenScraperKnown)
        return {};
    const ScrapeScreenScraperStatus& status = view.screenScraper;
    if (!status.enabled)
        return "ScreenScraper: off" + (status.disabledReason.empty() ? std::string() : " (" + status.disabledReason + ")");
    std::string text = "ScreenScraper: ";
    if (status.dailyRemaining >= 0)
        text += std::format("{} requests left today", status.dailyRemaining);
    else
        text += "on";
    return text;
}

std::string ScrapeProgressText::Scrape(const ScrapeProgressState::View& view)
{
    if (!view.started)
        return "Starting";
    const ScrapeCounts& c = view.counts;
    std::string text = std::format("Images {} of {}", c.slotsDone, view.slotsTotal);
    if (!view.lastFinished.empty())
        text += " | last: " + view.lastFinished;
    text += std::format(" | {} downloaded, {} from cache, {} not found, {} failed", c.downloaded, c.fromCache + c.seeded, c.notFound, c.failed);
    if (view.bytes != 0)
        text += " | " + BrowserFormat::Size(view.bytes);
    const std::string screenScraper = ScreenScraper(view);
    if (!screenScraper.empty())
        text += " | " + screenScraper;
    return text;
}

std::string ScrapeProgressText::Fill(const ScrapeProgressState::View& view)
{
    if (!view.isFill)
    {
        const std::string screenScraper = ScreenScraper(view);
        return screenScraper.empty() ? std::string("Starting") : "Starting | " + screenScraper;
    }
    const ScreenScraperCacheFillCounts& f = view.fill;
    std::string text = std::format("ScreenScraper cache: {} of {} games | {} found, {} not found, {} failed", f.done, f.toFetch, f.found, f.notFound, f.failed);
    const std::string screenScraper = ScreenScraper(view);
    if (!screenScraper.empty())
        text += " | " + screenScraper;
    return text;
}

float ScrapeProgressText::ScrapeFraction(const ScrapeProgressState::View& view)
{
    if (!view.started || view.slotsTotal == 0)
        return -1.0f;
    return static_cast<float>(static_cast<double>(view.counts.slotsDone) / static_cast<double>(view.slotsTotal));
}

float ScrapeProgressText::FillFraction(const ScrapeProgressState::View& view)
{
    if (!view.isFill || view.fill.toFetch == 0)
        return -1.0f;
    return static_cast<float>(static_cast<double>(view.fill.done) / static_cast<double>(view.fill.toFetch));
}

} // namespace RetroManager