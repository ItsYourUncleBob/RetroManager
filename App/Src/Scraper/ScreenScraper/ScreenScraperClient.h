#pragma once

#include <atomic>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "GDHttpClient.h"
#include "Scraper/ScreenScraper/ScreenScraperCredentials.h"
#include "Scraper/ScreenScraper/ScreenScraperFailure.h"
#include "Scraper/ScreenScraper/ScreenScraperGameInfo.h"
#include "Scraper/ScreenScraper/ScreenScraperGameQuery.h"
#include "Scraper/ScreenScraper/ScreenScraperSystemInfo.h"
#include "Scraper/ScreenScraper/ScreenScraperUserInfo.h"

namespace RetroManager
{

// The ScreenScraper API (https://api.screenscraper.fr/api2/) on a GenericData::GDHttpClient given by the caller, so tests use a fake.
// Every call is synchronous and blocks the calling (worker) thread. The object does not change after it is made, so several workers
// may call it at once (the HTTP client must allow that too; the library's real and fake clients do).
//
// The client does not limit the rate: a worker takes a permit from a ScreenScraperThrottle before each call.
//
// SECRETS. Every request URL carries devid, devpassword, ssid and sspassword. They never leave this class except in the URLs that
// BuildGameMediaUrl and BuildSystemMediaUrl return, which are for one request and must not be stored, logged or shown (use
// ScreenScraperUrl::Redacted for that). A failure's text never contains them.
class ScreenScraperClient
{
public:
    static constexpr std::string_view BaseUrl = "https://api.screenscraper.fr/api2/";
    // The name sent as softname and in the User-Agent.
    static constexpr std::string_view DefaultSoftwareName = "RetroManager";
    // A metadata call fails when nothing at all arrives for this long. Large: jeuInfos.php is routinely slow under load (25 to 38
    // seconds seen for a successful call), and only a really stalled connection should be cut.
    static constexpr int MetadataInactivityMs = 90000;
    // A media download fails when nothing arrives for this long.
    static constexpr int MediaInactivityMs = 30000;

    // http must outlive the client. credentials may leave the user pair empty (anonymous access).
    ScreenScraperClient(GenericData::GDHttpClient& http, ScreenScraperCredentials credentials, std::string softwareName = std::string(DefaultSoftwareName));

    // True when the developer id and password are present. Without them every call fails with AuthFailed and sends nothing.
    [[nodiscard]] bool IsConfigured() const;

    // ssuserInfos.php: the account's limits.
    [[nodiscard]] std::expected<ScreenScraperUserInfo, ScreenScraperFailure> UserInfo(const std::atomic<bool>* cancel = nullptr) const;

    // jeuInfos.php: one game's data and media list. By game id alone when query.gameId is set; otherwise systemeid, then md5, crc and sha1
    // for those known, then romnom and romtaille. No match is a failure with error NotFound (a definitive miss that may be remembered). The
    // result's scrubbedJson is the answer without credentials, ready for ScreenScraperRawStore::Save.
    [[nodiscard]] std::expected<ScreenScraperGameInfo, ScreenScraperFailure> GameInfo(const ScreenScraperGameQuery& query,
                                                                                      const std::atomic<bool>* cancel = nullptr) const;

    // systemesListe.php: every system with its media list.
    [[nodiscard]] std::expected<std::vector<ScreenScraperSystemInfo>, ScreenScraperFailure> SystemList(const std::atomic<bool>* cancel = nullptr) const;

    // The URL of one game media file (mediaJeu.php), with the credentials in it: build it when the download starts and drop it after. typeString is
    // the entry's type ("wheel"); region may be empty (no region filter), else the selector is "type(region)"; support is the entry's support
    // number or empty, else "[n]" is appended ("support-texture(us)[1]"). There is no output=json: the answer is the file itself.
    [[nodiscard]] std::string BuildGameMediaUrl(std::string_view systemId, std::string_view gameId, std::string_view typeString,
                                                std::string_view region, std::string_view support) const;
    // The same for a system's media file (mediaSysteme.php); no support number.
    [[nodiscard]] std::string BuildSystemMediaUrl(std::string_view systemId, std::string_view typeString, std::string_view region) const;

    // A GET request for a URL made by the two methods above, as the HTTP client's Download or Send wants it: this client's User-Agent, the
    // media inactivity timeout, redirects not followed (the query holds credentials).
    [[nodiscard]] GenericData::GDHttpRequest MediaRequest(std::string url) const;

    // A failure's text: the words for the error, the HTTP status and a short piece of a plain-text body, with the credential parameters and
    // the credential values themselves removed. Public for the code that makes its own requests with MediaRequest.
    [[nodiscard]] ScreenScraperFailure MakeFailure(ScreenScraperError error, int httpStatus, std::string_view what, std::string_view body) const;

private:
    // The URL of an endpoint with the common parameters (devid, devpassword, softname, output=json unless a media endpoint, ssid and
    // sspassword when the user pair is present) and the extra ones.
    [[nodiscard]] std::string BuildUrl(std::string_view endpoint, const std::vector<std::pair<std::string, std::string>>& extra, bool jsonOutput) const;
    // Sends a metadata request and returns the body of a 2xx answer, else the failure.
    [[nodiscard]] std::expected<std::string, ScreenScraperFailure> Fetch(std::string url, std::string_view what, const std::atomic<bool>* cancel) const;
    // A failure from a body that did not parse.
    [[nodiscard]] ScreenScraperFailure ParseFailure(int httpStatus, std::string_view what, std::string_view body) const;
    // Removes credential parameters and values from text.
    [[nodiscard]] std::string Sanitized(std::string_view text) const;

    GenericData::GDHttpClient& m_http;
    ScreenScraperCredentials m_credentials;
    std::string m_softwareName;
    std::string m_userAgent;
};

} // namespace RetroManager
