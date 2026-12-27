#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "JsonParser.h"
#include "Scraper/ScreenScraper/ScreenScraperParser.h"
#include "Support/TestScreenScraperAnswers.h"

using namespace RetroManager;
using RetroManagerTests::TestScreenScraperAnswers;

TEST_CASE("ScreenScraperParser::ParseUserInfo")
{
    SUBCASE("a made-up answer")
    {
        const auto info = ScreenScraperParser::ParseUserInfo(TestScreenScraperAnswers::UserInfo());
        REQUIRE(info);
        CHECK(info->valid);
        CHECK(info->maxThreads == 4);
        CHECK(info->requestsPerMinute == 60);
        CHECK(info->maxRequestsPerDay == 20000);
        CHECK(info->requestsToday == 120);
        CHECK(info->requestsFailedToday == 5);
        CHECK(info->maxFailedRequestsPerDay == 2000);
        CHECK(info->level == 3);
        CHECK(info->maxDownloadSpeed == 2000);
        CHECK(info->favouriteRegion == "eu");
    }
    SUBCASE("numbers as numbers, and the other field spellings")
    {
        const auto info = ScreenScraperParser::ParseUserInfo(
            R"({"response":{"ssuser":{"maxthreads":2,"requestspermin":30,"maxrequestsperday":500,"requeststodayok":7}}})");
        REQUIRE(info);
        CHECK(info->maxThreads == 2);
        CHECK(info->requestsPerMinute == 30);
        CHECK(info->maxRequestsPerDay == 500);
        CHECK(info->requestsToday == 7);
        CHECK(info->favouriteRegion.empty());
    }
    SUBCASE("missing limits mean one thread and no limits")
    {
        const auto info = ScreenScraperParser::ParseUserInfo(R"({"response":{"ssuser":{}}})");
        REQUIRE(info);
        CHECK(info->maxThreads == 1);
        CHECK(info->requestsPerMinute == 0);
        CHECK(info->maxRequestsPerDay == 0);
    }
    SUBCASE("the account's name is not kept anywhere in the result type")
    {
        // ScreenScraperUserInfo has no field for it; the only text field is the favourite region.
        const auto info = ScreenScraperParser::ParseUserInfo(TestScreenScraperAnswers::UserInfo());
        REQUIRE(info);
        CHECK(info->favouriteRegion.find(TestScreenScraperAnswers::UserName) == std::string::npos);
    }
    SUBCASE("failures")
    {
        CHECK(ScreenScraperParser::ParseUserInfo("Erreur : login").error() == ScreenScraperError::ParseError);
        CHECK(ScreenScraperParser::ParseUserInfo("[]").error() == ScreenScraperError::ParseError);
        CHECK(ScreenScraperParser::ParseUserInfo(R"({"response":{}})").error() == ScreenScraperError::ParseError);
        CHECK(ScreenScraperParser::ParseUserInfo(R"({"response":{"ssuser":"x"}})").error() == ScreenScraperError::ParseError);
    }
}

TEST_CASE("ScreenScraperParser::ParseGameInfo")
{
    SUBCASE("a made-up answer with every kind of entry")
    {
        const auto info = ScreenScraperParser::ParseGameInfo(TestScreenScraperAnswers::GameInfo());
        REQUIRE(info);
        CHECK(info->gameId == "12345");
        CHECK(info->systemId == "4");
        CHECK(info->name == "Zeta Quest");
        REQUIRE(info->medias.size() == 5);

        CHECK(info->medias[0].type == "box-2D");
        CHECK(info->medias[0].parent == "jeu");
        CHECK(info->medias[0].region == "wor");
        CHECK(info->medias[0].crc == "AABBCCDD");
        CHECK(info->medias[0].md5 == "0123456789abcdef0123456789abcdef");
        CHECK(info->medias[0].sha1 == "0123456789abcdef0123456789abcdef01234567");
        CHECK(info->medias[0].size == 123456);
        CHECK(info->medias[0].format == "png");
        CHECK(info->medias[0].support.empty());

        CHECK(info->medias[1].region == "us");
        CHECK(info->medias[1].format == "jpg");

        // A number where a string was expected, and a support number.
        CHECK(info->medias[2].type == "support-2D");
        CHECK(info->medias[2].support == "2");
        CHECK(info->medias[2].size == 4096);

        CHECK(info->medias[3].parent == "systeme");
        CHECK(info->medias[4].type == "video");
        CHECK(info->medias[4].region.empty());
        CHECK(info->medias[4].size == 0);
    }
    SUBCASE("no entry keeps a URL, and the parsed values hold no credential")
    {
        const auto info = ScreenScraperParser::ParseGameInfo(TestScreenScraperAnswers::GameInfo());
        REQUIRE(info);
        std::string all = info->gameId + info->systemId + info->name;
        for (const ScreenScraperMediaEntry& entry : info->medias)
            all += entry.type + entry.parent + entry.region + entry.support + entry.crc + entry.md5 + entry.sha1 + entry.format;
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(all));
        CHECK(all.find("http") == std::string::npos);
    }
    SUBCASE("names as a plain string, or the first one when no preferred region is there")
    {
        const auto plain = ScreenScraperParser::ParseGameInfo(R"({"response":{"jeu":{"id":"1","noms":"Plain Name"}}})");
        REQUIRE(plain);
        CHECK(plain->name == "Plain Name");
        const auto other = ScreenScraperParser::ParseGameInfo(
            R"({"response":{"jeu":{"id":"1","noms":[{"region":"jp","text":"First"},{"region":"fr","text":"Second"}]}}})");
        REQUIRE(other);
        CHECK(other->name == "First");
        const auto us = ScreenScraperParser::ParseGameInfo(
            R"({"response":{"jeu":{"id":1,"noms":[{"region":"eu","text":"Euro"},{"region":"us","text":"American"}]}}})");
        REQUIRE(us);
        CHECK(us->name == "American");
        CHECK(us->gameId == "1");
    }
    SUBCASE("a game without media")
    {
        const auto info = ScreenScraperParser::ParseGameInfo(R"({"response":{"jeu":{"id":"9"}}})");
        REQUIRE(info);
        CHECK(info->medias.empty());
    }
    SUBCASE("well-formed answers without a game are NotFound")
    {
        CHECK(ScreenScraperParser::ParseGameInfo(R"({"response":{}})").error() == ScreenScraperError::NotFound);
        CHECK(ScreenScraperParser::ParseGameInfo(R"({"response":{"jeu":[]}})").error() == ScreenScraperError::NotFound);
        CHECK(ScreenScraperParser::ParseGameInfo(R"({"response":{"jeu":{}}})").error() == ScreenScraperError::NotFound);
    }
    SUBCASE("anything else is a ParseError")
    {
        CHECK(ScreenScraperParser::ParseGameInfo("Erreur : Jeu non trouvee").error() == ScreenScraperError::ParseError);
        CHECK(ScreenScraperParser::ParseGameInfo("").error() == ScreenScraperError::ParseError);
        CHECK(ScreenScraperParser::ParseGameInfo(R"({"nothing":1})").error() == ScreenScraperError::ParseError);
    }
}

TEST_CASE("ScreenScraperParser::ParseSystemList")
{
    const auto systems = ScreenScraperParser::ParseSystemList(TestScreenScraperAnswers::SystemList());
    REQUIRE(systems);
    REQUIRE(systems->size() == 2);
    CHECK((*systems)[0].systemId == "4");
    // Names keyed by language: the preferred region first (us before eu here), not the first member.
    CHECK((*systems)[0].name == "Example Console US");
    REQUIRE((*systems)[0].medias.size() == 1);
    CHECK((*systems)[0].medias[0].type == "photo");
    CHECK((*systems)[1].systemId == "57");
    CHECK((*systems)[1].name == "Other Machine");
    CHECK((*systems)[1].medias.empty());

    CHECK(ScreenScraperParser::ParseSystemList(R"({"response":{}})").error() == ScreenScraperError::ParseError);
    CHECK(ScreenScraperParser::ParseSystemList("nope").error() == ScreenScraperError::ParseError);
}
