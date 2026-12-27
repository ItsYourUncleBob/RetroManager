#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "GDFakeHttpClient.h"
#include "GDFakeLoginStore.h"
#include "Scraper/ScreenScraper/ScreenScraperAccount.h"
#include "Scraper/ScreenScraper/ScreenScraperDevCredentials.h"
#include "Support/TestScreenScraperAnswers.h"

using namespace RetroManager;
using GenericData::GDFakeHttpClient;
using GenericData::GDFakeLoginStore;
using GenericData::GDHttpResponse;
using GenericData::GDLogin;
using RetroManagerTests::TestScreenScraperAnswers;

TEST_CASE("ScreenScraperAccount keeps the login under the old tool's name")
{
    CHECK(ScreenScraperAccount::TargetName == "RetroTools_ScreenScraper_User");

    GDFakeLoginStore store;
    SUBCASE("load, save, replace, remove")
    {
        auto none = ScreenScraperAccount::Load(store);
        REQUIRE(none);
        CHECK_FALSE(none->has_value());

        REQUIRE(ScreenScraperAccount::Save(store, GDLogin{TestScreenScraperAnswers::UserName, TestScreenScraperAnswers::UserPassword}));
        auto loaded = ScreenScraperAccount::Load(store);
        REQUIRE(loaded);
        REQUIRE(loaded->has_value());
        CHECK(loaded->value().userName == TestScreenScraperAnswers::UserName);
        CHECK(loaded->value().password == TestScreenScraperAnswers::UserPassword);

        // It is stored under exactly that name.
        auto direct = store.Get("RetroTools_ScreenScraper_User");
        REQUIRE(direct);
        CHECK(direct->has_value());

        REQUIRE(ScreenScraperAccount::Save(store, GDLogin{"other", "other-password"}));
        CHECK(ScreenScraperAccount::Load(store)->value().userName == "other");

        REQUIRE(ScreenScraperAccount::Remove(store));
        CHECK_FALSE(ScreenScraperAccount::Load(store)->has_value());
        CHECK(ScreenScraperAccount::Remove(store));
    }
    SUBCASE("a login needs both parts")
    {
        CHECK_FALSE(ScreenScraperAccount::Save(store, GDLogin{"", "pw"}));
        CHECK_FALSE(ScreenScraperAccount::Save(store, GDLogin{"name", ""}));
        CHECK_FALSE(ScreenScraperAccount::Load(store)->has_value());
    }
    SUBCASE("a failing store reports an error that does not hold the password")
    {
        store.SetFailing(true);
        const auto saved = ScreenScraperAccount::Save(store, GDLogin{TestScreenScraperAnswers::UserName, TestScreenScraperAnswers::UserPassword});
        REQUIRE_FALSE(saved);
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(saved.error().ToString()));
    }
}

TEST_CASE("ScreenScraperAccount::MakeCredentials")
{
    const ScreenScraperCredentials anonymous = ScreenScraperAccount::MakeCredentials(std::nullopt);
    CHECK(anonymous.userName.empty());
    CHECK(anonymous.userPassword.empty());
    CHECK(anonymous.devId == ScreenScraperDevCredentials::DevId());
    CHECK(anonymous.devPassword == ScreenScraperDevCredentials::DevPassword());

    const ScreenScraperCredentials full = ScreenScraperAccount::MakeCredentials(GDLogin{"someone", "secret"});
    CHECK(full.userName == "someone");
    CHECK(full.userPassword == "secret");
}

TEST_CASE("ScreenScraperAccount::Test is one ssuserInfos call")
{
    GDFakeHttpClient http;
    const ScreenScraperClient client(http, TestScreenScraperAnswers::Credentials());

    SUBCASE("a good login returns the limits")
    {
        GDHttpResponse response;
        response.status = 200;
        response.body = TestScreenScraperAnswers::UserInfo();
        http.QueueResponse(response);
        const auto info = ScreenScraperAccount::Test(client);
        REQUIRE(info);
        CHECK(info->maxThreads == 4);
        CHECK(http.Requests().size() == 1);
    }
    SUBCASE("a refused login is AuthFailed and is not retried")
    {
        GDHttpResponse response;
        response.status = 200;
        response.body = "Erreur de login : verifier vos identifiants";
        http.QueueResponse(response);
        const auto info = ScreenScraperAccount::Test(client);
        REQUIRE_FALSE(info);
        CHECK(info.error().error == ScreenScraperError::AuthFailed);
        CHECK(http.Requests().size() == 1);
    }
}

TEST_CASE("ScreenScraperDevCredentials::Decode undoes the single-byte XOR")
{
    // "abc" and "Zeta 1" hidden with made-up keys, written out as the generator writes them.
    const unsigned char key = 0x5A;
    const unsigned char hidden[] = {'a' ^ key, 'b' ^ key, 'c' ^ key};
    CHECK(ScreenScraperDevCredentials::Decode(hidden, sizeof(hidden), key) == "abc");
    CHECK(ScreenScraperDevCredentials::Decode(hidden, 2, key) == "ab");
    CHECK(ScreenScraperDevCredentials::Decode(hidden, 0, key).empty());

    const unsigned char plain[] = {'Z', 'e', 't', 'a', ' ', '1'};
    CHECK(ScreenScraperDevCredentials::Decode(plain, sizeof(plain), 0) == "Zeta 1");

    // Bytes above 0x7F (UTF-8) survive.
    const unsigned char accent[] = {0xC3 ^ 0x11, 0xA9 ^ 0x11};
    CHECK(ScreenScraperDevCredentials::Decode(accent, sizeof(accent), 0x11) == "\xC3\xA9");
}

TEST_CASE("ScreenScraperDevCredentials reports whether this build has them")
{
    // A build may or may not have the generated header: only the consistency is checked, never a value.
    const bool both = !ScreenScraperDevCredentials::DevId().empty() && !ScreenScraperDevCredentials::DevPassword().empty();
    CHECK(ScreenScraperDevCredentials::IsConfigured() == both);
}
