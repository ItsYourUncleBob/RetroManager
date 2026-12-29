#pragma once

#include <expected>
#include <filesystem>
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
    // A video or manual that is larger than the limit (also permanent).
    bool overLimit = false;
};

// A stored video or manual: the file is where the caller asked for it.
struct ScrapeFetchedFile
{
    std::uint64_t size = 0;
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
    // A video or manual (`type` says which; ScreenScraper only) streamed to `target`, which must be in an existing folder: the data goes to a ".part" file that replaces the target when
    // the whole file arrived, so a cancel, a failure or a file over `limitBytes` (0: no limit; the transfer stops when it is passed) leaves nothing behind but what was there.
    // The first bytes are checked (ScrapeFileCheck); the bytes that come are reported to ScrapeRunState::CountFileReceived as they arrive. Retries like Fetch.
    [[nodiscard]] std::expected<ScrapeFetchedFile, ScrapeFetchFailure> FetchFile(MediaSource source, const std::string& url, const std::filesystem::path& target,
                                                                               GameImageMediaType type, std::uint64_t limitBytes);
    // The size of the image at the URL, read from the first bytes only; nothing when it cannot be found out.
    [[nodiscard]] std::optional<ImageSizeProbe::Size> Peek(MediaSource source, const std::string& url);

private:
    // One request; the throttle permit (ScreenScraper) and the LaunchBox gate are taken here.
    struct FileTarget;
    std::expected<GenericData::GDHttpResponse, ScrapeFetchFailure> Request(MediaSource source, const std::string& url, std::uint64_t maxBodyBytes,
                                                                          FileTarget* file = nullptr);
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
