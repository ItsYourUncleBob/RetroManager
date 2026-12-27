// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "Scraper/ScreenScraper/ScreenScraperUrl.h"

using namespace RetroManager;

TEST_CASE("ScreenScraperUrl::Redacted removes the four credential parameters")
{
    const std::string base = "https://api.screenscraper.fr/api2/jeuInfos.php";

    SUBCASE("in the middle, at the start and at the end of a query")
    {
        CHECK(ScreenScraperUrl::Redacted(base + "?devid=A&devpassword=B&softname=X&ssid=C&sspassword=D&gameid=5") ==
              base + "?softname=X&gameid=5");
        CHECK(ScreenScraperUrl::Redacted(base + "?gameid=5&devid=A&sspassword=D") == base + "?gameid=5");
        CHECK(ScreenScraperUrl::Redacted(base + "?devid=A") == base);
        CHECK(ScreenScraperUrl::Redacted(base + "?devid=A&gameid=5") == base + "?gameid=5");
    }
    SUBCASE("names are compared without regard to case")
    {
        CHECK(ScreenScraperUrl::Redacted(base + "?DevPassword=B&x=1&SSID=C") == base + "?x=1");
    }
    SUBCASE("other parameters and look-alike names stay")
    {
        const std::string url = base + "?softname=ssid&mydevid=1&devidx=2&romnom=ssid%3Dx";
        CHECK(ScreenScraperUrl::Redacted(url) == url);
    }
    SUBCASE("a URL inside other text, and every occurrence")
    {
        CHECK(ScreenScraperUrl::Redacted("failed: " + base + "?devid=A&x=1 and again " + base + "?x=2&sspassword=D bye") ==
              "failed: " + base + "?x=1 and again " + base + "?x=2 bye");
    }
    SUBCASE("a value may hold encoded characters")
    {
        CHECK(ScreenScraperUrl::Redacted(base + "?sspassword=p%26w%3D1&x=1") == base + "?x=1");
    }
    SUBCASE("text without a URL is unchanged")
    {
        CHECK(ScreenScraperUrl::Redacted("nothing to see") == "nothing to see");
        CHECK(ScreenScraperUrl::Redacted("") == "");
    }
    SUBCASE("HasCredentialParameter agrees")
    {
        CHECK(ScreenScraperUrl::HasCredentialParameter(base + "?x=1&ssid=C"));
        CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(base + "?x=1"));
        CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(ScreenScraperUrl::Redacted(base + "?x=1&ssid=C")));
    }
}

TEST_CASE("ScreenScraperUrl::Encode and AppendParameter")
{
    CHECK(ScreenScraperUrl::Encode("Abc-1._~") == "Abc-1._~");
    CHECK(ScreenScraperUrl::Encode("a b&c=d") == "a%20b%26c%3Dd");
    CHECK(ScreenScraperUrl::Encode("caf\xC3\xA9") == "caf%C3%A9");
    CHECK(ScreenScraperUrl::Encode("wheel(wor)[1]", "()") == "wheel(wor)%5B1%5D");

    std::string url = "https://example.invalid/x";
    ScreenScraperUrl::AppendParameter(url, "a", "1 2");
    ScreenScraperUrl::AppendParameter(url, "b", "&");
    CHECK(url == "https://example.invalid/x?a=1%202&b=%26");
}
