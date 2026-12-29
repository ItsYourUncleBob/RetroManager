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
    if (view.liveKnown)
    {
        const ScreenScraperLiveSource::Numbers& live = view.live;
        std::string text = std::format("ScreenScraper: {} of {} threads busy (peak {}", live.inFlight, live.threadLimit, live.peakInFlight);
        if (live.accountThreads > live.threadLimit)
            text += std::format(", account allows {}", live.accountThreads);
        text += std::format("), {} request{}", live.requestsMade, live.requestsMade == 1 ? "" : "s");
        if (live.dailyRemaining >= 0)
            text += std::format(", {} left today", live.dailyRemaining);
        return text;
    }
    std::string text = "ScreenScraper: ";
    if (status.dailyRemaining >= 0)
        text += std::format("{} requests left today", status.dailyRemaining);
    else
        text += "on";
    return text;
}

std::string ScrapeProgressText::ScreenScraperSummary(const ScrapeScreenScraperStatus& status)
{
    if (!status.enabled)
        return "ScreenScraper: off" + (status.disabledReason.empty() ? std::string() : " (" + status.disabledReason + ")");
    std::string text = "ScreenScraper: on (account allows ";
    text += std::format("{} thread{}", status.maxThreads, status.maxThreads == 1 ? "" : "s");
    if (status.threadLimit > 0 && status.threadLimit < status.maxThreads)
        text += std::format(", limited to {} here", status.threadLimit);
    text += std::format("; at most {} {} busy at once; {} request{} made", status.peakInFlight, status.peakInFlight == 1 ? "was" : "were", status.requestsMade,
                        status.requestsMade == 1 ? "" : "s");
    if (status.requestsPerMinute > 0)
        text += std::format("; {} requests a minute allowed", status.requestsPerMinute);
    if (status.dailyRemaining >= 0)
        text += std::format("; {} requests left today", status.dailyRemaining);
    return text + ")";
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
    if (view.fileBytes != 0)
        text += " | videos and manuals " + BrowserFormat::Size(view.fileBytes);
    const std::string screenScraper = ScreenScraper(view);
    if (!screenScraper.empty())
        text += " | " + screenScraper;
    if (view.screenScraperKnown && view.screenScraper.workerThreads > 0)
        text += std::format(" | {} worker{}", view.screenScraper.workerThreads, view.screenScraper.workerThreads == 1 ? "" : "s");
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