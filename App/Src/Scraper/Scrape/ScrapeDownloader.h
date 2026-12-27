#pragma once

#include <expected>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "GDHttpClient.h"
#include "Scraper/Scrape/ImageSizeProbe.h"
#include "Scraper/Scrape/ScrapeEngineOptions.h"
#include "Scraper/Scrape/ScrapeRunState.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"

namespace RetroManager
{

// A checked image, in memory.
struct ScrapeFetchedImage
{
    std::string bytes;
    // Lower case, no dot.
    std::string extension;
    int width = 0;
    int height = 0;
};

struct ScrapeFetchFailure
{
    // Safe to show: never holds a credential or an unredacted ScreenScraper URL.
    std::string text;
    // The source answered with its "NOMEDIA" body (the image does not exist there).
    bool noMedia = false;
    bool cancelled = false;
    // The source says no (404, not an image): asking again at this URL is pointless.
    bool permanent = false;
};

// Downloads and peeks images (plan 7.5): checks the answer, retries, keeps to the limits of the sources. The files are written by the caller
// (ScrapeCacheAccess), only after the check: a failed or invalid download leaves nothing behind.
//
// Limits: LaunchBox downloads and peeks go one at a time (the old tool's kMaxConcurrent = 1; the images are on a CDN that does not like
// a crowd). Every ScreenScraper request of media, a peek too, takes a throttle permit, so the account's limits hold for them as for queries.
class ScrapeDownloader
{
public:
    ScrapeDownloader(GenericData::GDHttpClient& http, const ScreenScraperClient* screenScraper, ScreenScraperThrottle* throttle, ScrapeRunState& state,
                     const ScrapeEngineOptions& options);

    // The whole image at the URL. `format` is the source's own format text (ScreenScraper's), `urlForExtension` what the extension may be
    // read from when `format` is empty (empty for ScreenScraper, whose URL has no file name).
    [[nodiscard]] std::expected<ScrapeFetchedImage, ScrapeFetchFailure> Fetch(MediaSource source, const std::string& url, std::string_view format,
                                                                             std::string_view urlForExtension);
    // The size of the image at the URL, read from the first bytes only; nothing when it cannot be found out.
    [[nodiscard]] std::optional<ImageSizeProbe::Size> Peek(MediaSource source, const std::string& url);

private:
    // One request; the throttle permit (ScreenScraper) and the LaunchBox gate are taken here.
    std::expected<GenericData::GDHttpResponse, ScrapeFetchFailure> Request(MediaSource source, const std::string& url, std::uint64_t maxBodyBytes);
    bool Sleep(int ms) const;
    static std::string Extension(std::string_view format, std::string_view urlForExtension);

    GenericData::GDHttpClient& m_http;
    const ScreenScraperClient* m_screenScraper;
    ScreenScraperThrottle* m_throttle;
    ScrapeRunState& m_state;
    ScrapeEngineOptions m_options;
    std::mutex m_launchBoxGate;
};

} // namespace RetroManager
