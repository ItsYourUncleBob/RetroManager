#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "GDFakeHttpClient.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "Support/TestScreenScraperAnswers.h"

using namespace RetroManager;
using GenericData::Error;
using GenericData::GDFakeHttpClient;
using GenericData::GDHttpResponse;
using RetroManagerTests::TestScreenScraperAnswers;

namespace
{

constexpr const char* Api = "https://api.screenscraper.fr/api2/";

GDHttpResponse Answer(int status, std::string body)
{
    GDHttpResponse response;
    response.status = status;
    response.body = std::move(body);
    return response;
}

// The query of a recorded URL, decoded: name to value (names that repeat keep the last).
std::map<std::string, std::string> Query(const std::string& url)
{
    std::map<std::string, std::string> result;
    const std::size_t question = url.find('?');
    if (question == std::string::npos)
        return result;
    std::size_t at = question + 1;
    while (at <= url.size())
    {
        std::size_t end = url.find('&', at);
        if (end == std::string::npos)
            end = url.size();
        const std::string pair = url.substr(at, end - at);
        const std::size_t equals = pair.find('=');
        std::string value = equals == std::string::npos ? "" : pair.substr(equals + 1);
        std::string decoded;
        for (std::size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '%' && i + 2 < value.size())
            {
                decoded += static_cast<char>(std::stoi(value.substr(i + 1, 2), nullptr, 16));
                i += 2;
            }
            else
                decoded += value[i];
        }
        result[pair.substr(0, equals)] = decoded;
        at = end + 1;
    }
    return result;
}

std::string Path(const std::string& url)
{
    return url.substr(0, url.find('?'));
}

struct Fixture
{
    GDFakeHttpClient http;
    ScreenScraperClient client{http, TestScreenScraperAnswers::Credentials()};
};

void Work(const ScreenScraperClient& client, std::atomic<int>& found, int count)
{
    for (int i = 0; i < count; ++i)
    {
        ScreenScraperGameQuery query;
        query.gameId = "12345";
        if (client.GameInfo(query))
            ++found;
    }
}

} // namespace

TEST_CASE("ScreenScraperClient::UserInfo sends the common parameters and parses the answer")
{
    Fixture f;
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::UserInfo()));
    const auto info = f.client.UserInfo();
    REQUIRE(info);
    CHECK(info->maxThreads == 4);
    CHECK(info->requestsPerMinute == 60);
    CHECK(info->maxRequestsPerDay == 20000);
    CHECK(info->requestsToday == 120);

    const auto requests = f.http.Requests();
    REQUIRE(requests.size() == 1);
    CHECK(Path(requests[0].url) == std::string(Api) + "ssuserInfos.php");
    const auto query = Query(requests[0].url);
    CHECK(query.at("devid") == TestScreenScraperAnswers::DevId);
    CHECK(query.at("devpassword") == TestScreenScraperAnswers::DevPassword);
    CHECK(query.at("ssid") == TestScreenScraperAnswers::UserName);
    CHECK(query.at("sspassword") == TestScreenScraperAnswers::UserPassword);
    CHECK(query.at("softname") == "RetroManager");
    CHECK(query.at("output") == "json");
    CHECK(requests[0].method == "GET");
    CHECK(requests[0].userAgent == "RetroManager");
    CHECK(requests[0].receiveTimeoutMs == 90000);
    CHECK_FALSE(requests[0].followRedirects);
}

TEST_CASE("ScreenScraperClient: anonymous access sends no user pair")
{
    GDFakeHttpClient http;
    ScreenScraperCredentials credentials = TestScreenScraperAnswers::Credentials();
    credentials.userName.clear();
    credentials.userPassword.clear();
    const ScreenScraperClient client(http, credentials);
    http.QueueResponse(Answer(200, TestScreenScraperAnswers::UserInfo()));
    REQUIRE(client.UserInfo());
    const auto query = Query(http.Requests()[0].url);
    CHECK(query.contains("devid"));
    CHECK_FALSE(query.contains("ssid"));
    CHECK_FALSE(query.contains("sspassword"));
}

TEST_CASE("ScreenScraperClient: without developer credentials nothing is sent")
{
    GDFakeHttpClient http;
    const ScreenScraperClient client(http, ScreenScraperCredentials{});
    CHECK_FALSE(client.IsConfigured());
    const auto info = client.UserInfo();
    REQUIRE_FALSE(info);
    CHECK(info.error().error == ScreenScraperError::AuthFailed);
    CHECK(http.Requests().empty());
}

TEST_CASE("ScreenScraperClient::GameInfo identification order")
{
    Fixture f;
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));

    SUBCASE("by game id alone")
    {
        ScreenScraperGameQuery query;
        query.systemId = "4";
        query.gameId = "12345";
        query.md5 = "abc";
        query.romName = "Zeta Quest.sfc";
        query.romSize = 1024;
        const auto info = f.client.GameInfo(query);
        REQUIRE(info);
        const auto url = f.http.Requests()[0].url;
        CHECK(Path(url) == std::string(Api) + "jeuInfos.php");
        const auto parameters = Query(url);
        CHECK(parameters.at("gameid") == "12345");
        CHECK_FALSE(parameters.contains("systemeid"));
        CHECK_FALSE(parameters.contains("md5"));
        CHECK_FALSE(parameters.contains("romnom"));
        CHECK_FALSE(parameters.contains("romtaille"));
    }
    SUBCASE("by system, hashes and file name together")
    {
        ScreenScraperGameQuery query;
        query.systemId = "4";
        query.md5 = "0123456789ABCDEF0123456789ABCDEF";
        query.crc32 = "AABBCCDD";
        query.sha1 = "aa";
        query.romName = "Z\xC3\xA9ta Quest & Co [!].sfc";
        query.romSize = 524288;
        REQUIRE(f.client.GameInfo(query));
        const std::string url = f.http.Requests()[0].url;
        const auto parameters = Query(url);
        CHECK(parameters.at("systemeid") == "4");
        CHECK(parameters.at("md5") == "0123456789ABCDEF0123456789ABCDEF");
        CHECK(parameters.at("crc") == "AABBCCDD");
        CHECK(parameters.at("sha1") == "aa");
        CHECK(parameters.at("romnom") == "Z\xC3\xA9ta Quest & Co [!].sfc");
        CHECK(parameters.at("romtaille") == "524288");
        CHECK_FALSE(parameters.contains("gameid"));
        // The name is encoded: one space is %20, "&" is %26, the accent is two %XX bytes.
        CHECK(url.find("romnom=Z%C3%A9ta%20Quest%20%26%20Co%20%5B%21%5D.sfc") != std::string::npos);
    }
    SUBCASE("name and size only, no hashes")
    {
        ScreenScraperGameQuery query;
        query.systemId = "57";
        query.romName = "Disc.chd";
        REQUIRE(f.client.GameInfo(query));
        const auto parameters = Query(f.http.Requests()[0].url);
        CHECK(parameters.at("romnom") == "Disc.chd");
        CHECK_FALSE(parameters.contains("romtaille"));
        CHECK_FALSE(parameters.contains("md5"));
        CHECK_FALSE(parameters.contains("crc"));
    }
}

TEST_CASE("ScreenScraperClient::GameInfo returns the game and a scrubbed copy of the answer")
{
    Fixture f;
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));
    ScreenScraperGameQuery query;
    query.gameId = "12345";
    const auto info = f.client.GameInfo(query);
    REQUIRE(info);
    CHECK(info->gameId == "12345");
    CHECK(info->name == "Zeta Quest");
    CHECK(info->medias.size() == 5);
    CHECK_FALSE(info->scrubbedJson.empty());
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(info->scrubbedJson));
    CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(info->scrubbedJson));
    CHECK(info->scrubbedJson.find("Zeta Quest") != std::string::npos);
}

TEST_CASE("ScreenScraperClient::GameInfo: misses, errors and what is transient")
{
    ScreenScraperGameQuery query;
    query.systemId = "4";
    query.romName = "Missing.sfc";

    struct Case
    {
        int status;
        std::string body;
        ScreenScraperError error;
    };
    const std::vector<Case> cases = {
        {404, "Erreur : Rom/Iso/Dossier non trouv\xC3\xA9""e !", ScreenScraperError::NotFound},
        {200, R"({"response":{}})", ScreenScraperError::NotFound},
        {200, "Erreur : Jeu non trouv\xC3\xA9 !", ScreenScraperError::NotFound},
        {200, "Erreur de login : verifiez devid", ScreenScraperError::AuthFailed},
        {403, "", ScreenScraperError::AuthFailed},
        {429, "", ScreenScraperError::ThreadLimit},
        {430, "Votre quota est depasse", ScreenScraperError::DailyQuotaExceeded},
        {431, "", ScreenScraperError::TooManyUnrecognized},
        {426, "", ScreenScraperError::SoftwareNameBlacklisted},
        {200, "API closed for non-members", ScreenScraperError::ApiClosed},
        {200, "<html>no</html>", ScreenScraperError::ParseError},
        {200, "{broken json", ScreenScraperError::ParseError},
        {503, "", ScreenScraperError::Network},
    };
    for (const Case& c : cases)
    {
        Fixture f;
        f.http.QueueResponse(Answer(c.status, c.body));
        const auto info = f.client.GameInfo(query);
        REQUIRE_FALSE(info);
        CHECK_MESSAGE(info.error().error == c.error, "status " << c.status << " body " << c.body);
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(info.error().text));
        CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(info.error().text));
        CHECK_FALSE(info.error().text.empty());
    }
}

TEST_CASE("ScreenScraperClient: a failure text never holds a credential, whatever the lower layer says")
{
    Fixture f;
    // An error whose text echoes the request, as a careless layer might.
    f.http.QueueError(Error("could not reach " + TestScreenScraperAnswers::EchoedCommand()));
    f.http.QueueError(Error(std::string("the password ") + TestScreenScraperAnswers::UserPassword + " was refused"));
    f.http.QueueResponse(Answer(200, "Erreur : " + TestScreenScraperAnswers::EchoedCommand()));
    ScreenScraperGameQuery query;
    query.gameId = "1";
    for (int i = 0; i < 3; ++i)
    {
        const auto info = f.client.GameInfo(query);
        REQUIRE_FALSE(info);
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(info.error().text));
        CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(info.error().text));
    }
}

TEST_CASE("ScreenScraperClient: network failure and cancellation")
{
    Fixture f;
    f.http.QueueError(Error("connection refused"));
    ScreenScraperGameQuery query;
    query.gameId = "1";
    const auto failed = f.client.GameInfo(query);
    REQUIRE_FALSE(failed);
    CHECK(failed.error().error == ScreenScraperError::Network);
    CHECK(failed.error().httpStatus == 0);

    f.http.QueueError(GenericData::GDHttpClient::CancelledError());
    const auto cancelled = f.client.GameInfo(query);
    REQUIRE_FALSE(cancelled);
    CHECK(cancelled.error().error == ScreenScraperError::Cancelled);

    // A flag that is already set sends nothing.
    const std::size_t before = f.http.Requests().size();
    std::atomic<bool> cancel{true};
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));
    const auto none = f.client.GameInfo(query, &cancel);
    REQUIRE_FALSE(none);
    CHECK(none.error().error == ScreenScraperError::Cancelled);
    CHECK(f.http.Requests().size() == before);
}

TEST_CASE("ScreenScraperClient::SystemList")
{
    Fixture f;
    f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::SystemList()));
    const auto systems = f.client.SystemList();
    REQUIRE(systems);
    CHECK(systems->size() == 2);
    CHECK(Path(f.http.Requests()[0].url) == std::string(Api) + "systemesListe.php");

    f.http.QueueResponse(Answer(200, "not json"));
    CHECK(f.client.SystemList().error().error == ScreenScraperError::ParseError);
}

TEST_CASE("ScreenScraperClient media URLs")
{
    Fixture f;

    SUBCASE("a manual has its own endpoint, a video the usual one")
    {
        CHECK(Path(f.client.BuildGameMediaUrl("4", "12345", "manuel", "wor", "")) == std::string(Api) + "mediaManuelJeu.php");
        CHECK(Path(f.client.BuildGameMediaUrl("4", "12345", "video-normalized", "wor", "")) == std::string(Api) + "mediaJeu.php");
    }
    SUBCASE("game media with region and support")
    {
        const std::string url = f.client.BuildGameMediaUrl("4", "12345", "support-texture", "us", "1");
        CHECK(Path(url) == std::string(Api) + "mediaJeu.php");
        const auto query = Query(url);
        CHECK(query.at("systemeid") == "4");
        CHECK(query.at("jeuid") == "12345");
        CHECK(query.at("media") == "support-texture(us)[1]");
        CHECK(query.at("devid") == TestScreenScraperAnswers::DevId);
        CHECK(query.at("sspassword") == TestScreenScraperAnswers::UserPassword);
        CHECK_FALSE(query.contains("output"));
        CHECK(url.find("media=support-texture(us)%5B1%5D") != std::string::npos);
    }
    SUBCASE("without region and support")
    {
        CHECK(Query(f.client.BuildGameMediaUrl("4", "12345", "wheel", "", "")).at("media") == "wheel");
        CHECK(Query(f.client.BuildGameMediaUrl("4", "12345", "wheel", "wor", "")).at("media") == "wheel(wor)");
        CHECK(Query(f.client.BuildGameMediaUrl("4", "12345", "box-2D", "", "2")).at("media") == "box-2D[2]");
    }
    SUBCASE("system media")
    {
        const std::string url = f.client.BuildSystemMediaUrl("57", "BoitierConsole3D", "eu");
        CHECK(Path(url) == std::string(Api) + "mediaSysteme.php");
        const auto query = Query(url);
        CHECK(query.at("systemeid") == "57");
        CHECK(query.at("media") == "BoitierConsole3D(eu)");
        CHECK_FALSE(query.contains("jeuid"));
        CHECK_FALSE(query.contains("output"));
        CHECK(Query(f.client.BuildSystemMediaUrl("57", "photo", "")).at("media") == "photo");
    }
    SUBCASE("redacted, a media URL shows only the selector")
    {
        const std::string shown = ScreenScraperUrl::Redacted(f.client.BuildGameMediaUrl("4", "12345", "wheel", "wor", ""));
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(shown));
        CHECK(shown.find("softname=RetroManager") != std::string::npos);
        CHECK(shown.find("jeuid=12345") != std::string::npos);
    }
    SUBCASE("the media request")
    {
        const auto request = f.client.MediaRequest(f.client.BuildGameMediaUrl("4", "1", "ss", "", ""));
        CHECK(request.method == "GET");
        CHECK(request.userAgent == "RetroManager");
        CHECK(request.receiveTimeoutMs == 30000);
        CHECK_FALSE(request.followRedirects);
    }
}

TEST_CASE("ScreenScraperClient may be used from several threads at once")
{
    Fixture f;
    constexpr int Threads = 6;
    constexpr int PerThread = 5;
    for (int i = 0; i < Threads * PerThread; ++i)
        f.http.QueueResponse(Answer(200, TestScreenScraperAnswers::GameInfo()));

    std::atomic<int> found{0};
    std::vector<std::thread> workers;
    for (int t = 0; t < Threads; ++t)
    {
        workers.emplace_back(Work, std::ref(f.client), std::ref(found), PerThread);
    }
    for (std::thread& worker : workers)
        worker.join();
    CHECK(found == Threads * PerThread);
    CHECK(f.http.Requests().size() == static_cast<std::size_t>(Threads * PerThread));
}
