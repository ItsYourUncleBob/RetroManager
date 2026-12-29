#include "Scraper/ScreenScraper/ScreenScraperClient.h"

#include <cctype>

#include "Error.h"
#include "GDHttpRequest.h"
#include "GDHttpResponse.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"
#include "Scraper/ScreenScraper/ScreenScraperParser.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "StringUtil.h"

using GenericData::GDHttpClient;
using GenericData::GDHttpRequest;
using GenericData::GDHttpResponse;

namespace RetroManager
{

namespace
{

// Characters of a media selector that stay as they are: "wheel(wor)" is what the server reads.
constexpr std::string_view SelectorSafe = "()";

} // namespace

ScreenScraperClient::ScreenScraperClient(GDHttpClient& http, ScreenScraperCredentials credentials, std::string softwareName)
    : m_http(http)
    , m_credentials(std::move(credentials))
    , m_softwareName(std::move(softwareName))
    , m_userAgent(m_softwareName)
{
}

bool ScreenScraperClient::IsConfigured() const
{
    return !m_credentials.devId.empty() && !m_credentials.devPassword.empty();
}

std::string ScreenScraperClient::Sanitized(std::string_view text) const
{
    std::string result = ScreenScraperUrl::Redacted(text);
    // The values themselves, wherever they ended up (an error text of a lower layer, a body that echoes the request). A very short value
    // is left: replacing every "a" would only make the text unreadable.
    for (const std::string* secret : {&m_credentials.devId, &m_credentials.devPassword, &m_credentials.userName, &m_credentials.userPassword})
    {
        if (secret->size() >= 4)
            result = GenericData::StringUtil::Replace(result, *secret, "***");
    }
    return result;
}

ScreenScraperFailure ScreenScraperClient::MakeFailure(ScreenScraperError error, int httpStatus, std::string_view what, std::string_view body) const
{
    std::string text(what);
    text += ": ";
    text += ScreenScraperErrors::Describe(error);
    if (httpStatus != 0)
        text += " (HTTP " + std::to_string(httpStatus) + ")";
    // A plain-text body is usually the server's own explanation ("Erreur : ..."); JSON and HTML are not shown.
    const std::string_view trimmed = GenericData::StringUtil::Trim(body);
    if (!trimmed.empty() && trimmed.front() != '{' && trimmed.front() != '[' && trimmed.front() != '<')
    {
        std::string excerpt;
        for (const char c : trimmed.substr(0, 160))
            excerpt += (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) ? ' ' : c;
        text += ": " + excerpt;
    }
    return ScreenScraperFailure{error, httpStatus, Sanitized(text)};
}

ScreenScraperFailure ScreenScraperClient::ParseFailure(int httpStatus, std::string_view what, std::string_view body) const
{
    return MakeFailure(ScreenScraperErrors::Classify(httpStatus, body), httpStatus, what, body);
}

std::string ScreenScraperClient::BuildUrl(std::string_view endpoint, const std::vector<std::pair<std::string, std::string>>& extra,
                                          bool jsonOutput) const
{
    std::string url(BaseUrl);
    url += endpoint;
    ScreenScraperUrl::AppendParameter(url, "devid", m_credentials.devId);
    ScreenScraperUrl::AppendParameter(url, "devpassword", m_credentials.devPassword);
    ScreenScraperUrl::AppendParameter(url, "softname", m_softwareName);
    if (jsonOutput)
        ScreenScraperUrl::AppendParameter(url, "output", "json");
    // Anonymous access is valid: the user pair is sent only when both parts are there.
    if (!m_credentials.userName.empty() && !m_credentials.userPassword.empty())
    {
        ScreenScraperUrl::AppendParameter(url, "ssid", m_credentials.userName);
        ScreenScraperUrl::AppendParameter(url, "sspassword", m_credentials.userPassword);
    }
    for (const auto& [name, value] : extra)
        ScreenScraperUrl::AppendParameter(url, name, value, name == "media" ? SelectorSafe : std::string_view());
    return url;
}

GDHttpRequest ScreenScraperClient::MediaRequest(std::string url) const
{
    GDHttpRequest request;
    request.url = std::move(url);
    request.userAgent = m_userAgent;
    request.receiveTimeoutMs = MediaInactivityMs;
    request.followRedirects = false;
    return request;
}

std::expected<std::string, ScreenScraperFailure> ScreenScraperClient::Fetch(std::string url, std::string_view what,
                                                                           const std::atomic<bool>* cancel) const
{
    if (!IsConfigured())
        return std::unexpected(MakeFailure(ScreenScraperError::AuthFailed, 0, what, "this build has no ScreenScraper developer credentials"));

    GDHttpRequest request;
    request.url = std::move(url);
    request.userAgent = m_userAgent;
    request.receiveTimeoutMs = MetadataInactivityMs;
    request.followRedirects = false;

    auto response = m_http.Send(request, cancel);
    if (!response)
    {
        if (GDHttpClient::IsCancelled(response.error()))
            return std::unexpected(ScreenScraperFailure{ScreenScraperError::Cancelled, 0, std::string(what) + ": cancelled"});
        return std::unexpected(MakeFailure(ScreenScraperError::Network, 0, what, response.error().Message()));
    }
    if (response->status < 200 || response->status >= 300)
        return std::unexpected(ParseFailure(response->status, what, response->body));
    // The status of a success is not kept: a body that is not the expected JSON is classified with it by the caller.
    return std::move(response->body);
}

std::expected<ScreenScraperUserInfo, ScreenScraperFailure> ScreenScraperClient::UserInfo(const std::atomic<bool>* cancel) const
{
    auto body = Fetch(BuildUrl("ssuserInfos.php", {}, true), "ssuserInfos", cancel);
    if (!body)
        return std::unexpected(body.error());
    auto info = ScreenScraperParser::ParseUserInfo(*body);
    if (!info)
        return std::unexpected(ParseFailure(200, "ssuserInfos", *body));
    return *info;
}

std::expected<ScreenScraperGameInfo, ScreenScraperFailure> ScreenScraperClient::GameInfo(const ScreenScraperGameQuery& query,
                                                                                         const std::atomic<bool>* cancel) const
{
    std::vector<std::pair<std::string, std::string>> params;
    if (!query.gameId.empty())
    {
        params.emplace_back("gameid", query.gameId);
    }
    else
    {
        if (!query.systemId.empty())
            params.emplace_back("systemeid", query.systemId);
        if (!query.md5.empty())
            params.emplace_back("md5", query.md5);
        if (!query.crc32.empty())
            params.emplace_back("crc", query.crc32);
        if (!query.sha1.empty())
            params.emplace_back("sha1", query.sha1);
        if (!query.romName.empty())
            params.emplace_back("romnom", query.romName);
        if (query.romSize > 0)
            params.emplace_back("romtaille", std::to_string(query.romSize));
    }

    auto body = Fetch(BuildUrl("jeuInfos.php", params, true), "jeuInfos", cancel);
    if (!body)
        return std::unexpected(body.error());
    auto info = ScreenScraperParser::ParseGameInfo(*body);
    if (!info)
    {
        if (info.error() == ScreenScraperError::NotFound)
            return std::unexpected(MakeFailure(ScreenScraperError::NotFound, 200, "jeuInfos", {}));
        return std::unexpected(ParseFailure(200, "jeuInfos", *body));
    }
    auto scrubbed = ScreenScraperRawStore::Scrub(*body);
    if (!scrubbed)
        return std::unexpected(MakeFailure(ScreenScraperError::ParseError, 200, "jeuInfos", {}));
    info->scrubbedJson = std::move(*scrubbed);
    return *std::move(info);
}

std::expected<std::vector<ScreenScraperSystemInfo>, ScreenScraperFailure> ScreenScraperClient::SystemList(const std::atomic<bool>* cancel) const
{
    auto body = Fetch(BuildUrl("systemesListe.php", {}, true), "systemesListe", cancel);
    if (!body)
        return std::unexpected(body.error());
    auto systems = ScreenScraperParser::ParseSystemList(*body);
    if (!systems)
        return std::unexpected(ParseFailure(200, "systemesListe", *body));
    return *std::move(systems);
}

std::string ScreenScraperClient::BuildGameMediaUrl(std::string_view systemId, std::string_view gameId, std::string_view typeString,
                                                   std::string_view region, std::string_view support) const
{
    // A multi-support type needs "[n]" after the selector, or the server answers NOMEDIA for every region of a multi-disc game.
    std::string selector(typeString);
    if (!region.empty())
        selector += "(" + std::string(region) + ")";
    if (!support.empty())
        selector += "[" + std::string(support) + "]";
    // The manual has its own endpoint; pictures and videos come from mediaJeu.php.
    const char* endpoint = typeString == "manuel" ? "mediaManuelJeu.php" : "mediaJeu.php";
    return BuildUrl(endpoint, {{"systemeid", std::string(systemId)}, {"jeuid", std::string(gameId)}, {"media", selector}}, false);
}

std::string ScreenScraperClient::BuildSystemMediaUrl(std::string_view systemId, std::string_view typeString, std::string_view region) const
{
    std::string selector(typeString);
    if (!region.empty())
        selector += "(" + std::string(region) + ")";
    return BuildUrl("mediaSysteme.php", {{"systemeid", std::string(systemId)}, {"media", selector}}, false);
}

} // namespace RetroManager
