#include "Scraper/Scrape/ScrapeDownloader.h"

#include <chrono>
#include <thread>

#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/Scrape/ScrapeFileCheck.h"
#include "Scraper/Scrape/ScrapeImageCheck.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::GDHttpClient;
using GenericData::GDHttpRequest;
using GenericData::GDHttpResponse;

namespace
{

bool PngComplete(std::string_view bytes)
{
    if (!bytes.starts_with("\x89PNG"))
        return true;
    const std::size_t from = bytes.size() > 64 ? bytes.size() - 64 : 0;
    return bytes.find("IEND", from) != std::string_view::npos;
}

std::string PathOfUrl(std::string_view url)
{
    const std::size_t cut = url.find_first_of("?#");
    return std::string(cut == std::string_view::npos ? url : url.substr(0, cut));
}

// Bytes of a file that is coming are passed on to the run as they are written (the downloading thread calls this).
class FileProgress : public GenericData::GDHttpProgressListener
{
public:
    explicit FileProgress(ScrapeRunState& state) : m_state(state) {}
    void OnProgress(std::uint64_t received, std::uint64_t total) override
    {
        (void)total;
        if (received > m_last)
            m_state.CountFileReceived(received - m_last);
        m_last = received;
    }

private:
    ScrapeRunState& m_state;
    std::uint64_t m_last = 0;
};

} // namespace

// What a download to a file goes through: where it goes, how large it may be and where its progress is told.
struct ScrapeDownloader::FileTarget
{
    std::filesystem::path path;
    GenericData::GDHttpProgress progress;
};

ScrapeDownloader::ScrapeDownloader(GDHttpClient& http, const ScreenScraperClient* screenScraper, ScreenScraperThrottle* throttle, ScrapeRunState& state,
                                   const ScrapeEngineOptions& options)
    : m_http(http), m_screenScraper(screenScraper), m_throttle(throttle), m_state(state), m_options(options)
{
}

bool ScrapeDownloader::Sleep(int ms) const
{
    int left = ms;
    while (left > 0)
    {
        if (m_state.Cancelled())
            return false;
        const int step = left < 50 ? left : 50;
        std::this_thread::sleep_for(std::chrono::milliseconds(step));
        left -= step;
    }
    return !m_state.Cancelled();
}

std::string ScrapeDownloader::Extension(std::string_view format, std::string_view urlForExtension)
{
    return ScrapeCachePaths::FileExtension(format, PathOfUrl(urlForExtension));
}

std::expected<GDHttpResponse, ScrapeFetchFailure> ScrapeDownloader::Request(MediaSource source, const std::string& url, std::uint64_t maxBodyBytes,
                                                                                       FileTarget* file)
{
    const bool screenScraper = source == MediaSource::ScreenScraper;
    if (screenScraper && (m_screenScraper == nullptr || m_throttle == nullptr || !m_state.ScreenScraperEnabled()))
        return std::unexpected(ScrapeFetchFailure{"ScreenScraper is not available", false, false, true});

    GDHttpRequest request;
    if (screenScraper)
        request = m_screenScraper->MediaRequest(url);
    else
    {
        request.url = url;
        request.userAgent = LaunchBoxFiles::UserAgent;
        request.followRedirects = true;
    }
    request.receiveTimeoutMs = m_options.inactivityTimeoutMs;
    request.maxBodyBytes = maxBodyBytes;

    std::optional<ScreenScraperThrottle::Permit> permit;
    std::unique_lock<std::mutex> gate(m_launchBoxGate, std::defer_lock);
    if (screenScraper)
    {
        auto got = m_throttle->Acquire(&m_state.CancelFlag());
        if (!got)
        {
            if (got.error().error == ScreenScraperError::Cancelled)
                return std::unexpected(ScrapeFetchFailure{"cancelled", false, true, false});
            if (ScreenScraperErrors::IsTransient(got.error().error) == false)
                m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(got.error().error)));
            return std::unexpected(ScrapeFetchFailure{std::string(ScreenScraperErrors::Describe(got.error().error)), false, false, true});
        }
        permit.emplace(std::move(*got));
    }
    else
        gate.lock();

    if (m_state.Cancelled())
        return std::unexpected(ScrapeFetchFailure{"cancelled", false, true, false});
    m_state.CountHttp();
    auto response = file != nullptr ? m_http.Download(request, file->path, &file->progress, &m_state.CancelFlag()) : m_http.Send(request, &m_state.CancelFlag());
    if (screenScraper)
        m_state.SetScreenScraperRemaining(m_throttle->DailyRemaining());
    if (!response)
    {
        if (GDHttpClient::IsCancelled(response.error()))
            return std::unexpected(ScrapeFetchFailure{"cancelled", false, true, false});
        // The message of the HTTP layer names the URL for some errors: say only what is safe.
        return std::unexpected(ScrapeFetchFailure{screenScraper ? "no answer from ScreenScraper" : "no answer from the server", false, false, false});
    }
    return std::move(*response);
}

std::expected<ScrapeFetchedImage, ScrapeFetchFailure> ScrapeDownloader::Fetch(MediaSource source, const std::string& url, std::string_view format,
                                                                              std::string_view urlForExtension)
{
    const bool screenScraper = source == MediaSource::ScreenScraper;
    const int attempts = 1 + (m_options.downloadRetries < 0 ? 0 : m_options.downloadRetries);
    ScrapeFetchFailure last{"the download failed", false, false, false};
    for (int attempt = 1; attempt <= attempts; ++attempt)
    {
        auto response = Request(source, url, 0);
        if (!response)
        {
            last = response.error();
            if (last.cancelled || last.permanent)
                return std::unexpected(last);
        }
        else
        {
            const int status = response->status;
            const std::string& body = response->body;
            if (status >= 200 && status < 300)
            {
                m_state.CountReceived(body.size());
                std::string_view trimmed(body);
                if (ScrapeImageCheck::IsNoMediaSentinel(trimmed.substr(0, 64)) && body.size() < 64)
                    return std::unexpected(ScrapeFetchFailure{"the source has no such image (NOMEDIA)", true, false, true});
                ScrapeFetchedImage image;
                image.extension = Extension(format, urlForExtension);
                bool valid = false;
                if (image.extension == "svg")
                    valid = ScrapeImageCheck::LooksLikeValidSvg(body);
                else if (ScrapeImageCheck::LooksLikeValidImage(body))
                {
                    const std::optional<ImageSizeProbe::Size> size = ImageSizeProbe::Probe(body);
                    valid = size.has_value() && PngComplete(body);
                    if (valid)
                    {
                        image.width = size->width;
                        image.height = size->height;
                    }
                }
                // A body that is shorter than the server said it would be: the connection broke.
                if (valid)
                    if (const std::string* length = response->FindHeader("Content-Length"))
                    {
                        const unsigned long long promised = std::strtoull(length->c_str(), nullptr, 10);
                        if (promised != 0 && body.size() < promised)
                            valid = false;
                    }
                if (valid)
                {
                    image.bytes = body;
                    m_state.CountDownload(screenScraper, body.size());
                    return image;
                }
                last = ScrapeFetchFailure{"the answer is not a complete image", false, false, false};
            }
            else if (status == 404 || status == 403 || status == 410)
                return std::unexpected(ScrapeFetchFailure{"the source does not have the image (HTTP " + std::to_string(status) + ")", false, false, true});
            else if (screenScraper && (status == 430 || status == 401 || status == 426 || status == 423 || status == 431))
            {
                const ScreenScraperError error = ScreenScraperErrors::Classify(status, body.substr(0, 512));
                m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(error)));
                return std::unexpected(ScrapeFetchFailure{std::string(ScreenScraperErrors::Describe(error)), false, false, true});
            }
            else
                last = ScrapeFetchFailure{"the source answered HTTP " + std::to_string(status), false, false, status >= 400 && status < 500 && status != 429};
            if (last.permanent)
                return std::unexpected(last);
        }
        if (attempt < attempts && !Sleep(m_options.downloadBackoffMs * attempt))
            return std::unexpected(ScrapeFetchFailure{"cancelled", false, true, false});
    }
    return std::unexpected(last);
}

std::expected<ScrapeFetchedFile, ScrapeFetchFailure> ScrapeDownloader::FetchFile(MediaSource source, const std::string& url, const std::filesystem::path& target,
                                                                                 GameImageMediaType type, std::uint64_t limitBytes)
{
    const bool screenScraper = source == MediaSource::ScreenScraper;
    const MediaKind kind = MediaKinds::Of(type);
    const char* what = kind == MediaKind::Video ? "video" : "manual";
    const int attempts = 1 + (m_options.downloadRetries < 0 ? 0 : m_options.downloadRetries);
    ScrapeFetchFailure last{"the download failed", false, false, false};
    for (int attempt = 1; attempt <= attempts; ++attempt)
    {
        FileProgress listener(m_state);
        FileTarget file;
        file.path = target;
        file.progress.listener = &listener;
        auto response = Request(source, url, limitBytes, &file);
        if (!response)
        {
            last = response.error();
            if (last.cancelled || last.permanent)
                return std::unexpected(last);
        }
        else
        {
            const int status = response->status;
            if (status >= 200 && status < 300)
            {
                if (response->truncated)
                {
                    ScrapeFetchFailure over{std::string("the ") + what + " is larger than the limit set in the scraper configuration", false, false, true};
                    over.overLimit = true;
                    return std::unexpected(over);
                }
                if (ScrapeFileCheck::IsNoMedia(target))
                    return std::unexpected(ScrapeFetchFailure{std::string("the source has no such ") + what + " (NOMEDIA)", true, false, true});
                std::uint64_t size = 0;
                if (ScrapeFileCheck::FileLooksValid(kind, target, size))
                {
                    m_state.CountFileDownload(kind, size);
                    return ScrapeFetchedFile{size};
                }
                last = ScrapeFetchFailure{std::string("the answer is not a complete ") + what, false, false, false};
            }
            else if (status == 404 || status == 403 || status == 410)
                return std::unexpected(ScrapeFetchFailure{"the source does not have the " + std::string(what) + " (HTTP " + std::to_string(status) + ")", false, false, true});
            else if (screenScraper && (status == 430 || status == 401 || status == 426 || status == 423 || status == 431))
            {
                const ScreenScraperError error = ScreenScraperErrors::Classify(status, response->body.substr(0, 512));
                m_state.DisableScreenScraper(std::string(ScreenScraperErrors::Describe(error)));
                return std::unexpected(ScrapeFetchFailure{std::string(ScreenScraperErrors::Describe(error)), false, false, true});
            }
            else
                last = ScrapeFetchFailure{"the source answered HTTP " + std::to_string(status), false, false, status >= 400 && status < 500 && status != 429};
            if (last.permanent)
                return std::unexpected(last);
        }
        if (attempt < attempts && !Sleep(m_options.downloadBackoffMs * attempt))
            return std::unexpected(ScrapeFetchFailure{"cancelled", false, true, false});
    }
    return std::unexpected(last);
}

std::optional<ImageSizeProbe::Size> ScrapeDownloader::Peek(MediaSource source, const std::string& url)
{
    m_state.CountPeek();
    auto response = Request(source, url, m_options.peekBytes);
    if (!response || response->status < 200 || response->status >= 300)
        return std::nullopt;
    m_state.CountReceived(response->body.size());
    return ImageSizeProbe::Probe(response->body);
}

} // namespace RetroManager
