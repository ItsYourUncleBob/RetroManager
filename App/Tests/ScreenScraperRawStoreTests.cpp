#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "JsonParser.h"
#include "Scraper/ScreenScraper/ScreenScraperRawStore.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "Support/TestFolder.h"
#include "Support/TestScreenScraperAnswers.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;
using RetroManagerTests::TestScreenScraperAnswers;

namespace
{

// Every file below the folder, concatenated: what a leak could be in.
std::string AllBytes(const std::filesystem::path& folder)
{
    std::string all;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder))
    {
        all += entry.path().generic_string();
        if (entry.is_regular_file())
        {
            std::ifstream in(entry.path(), std::ios::binary);
            all.append(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
    }
    return all;
}

// An answer with fake credentials in every kind of place, including fields nobody planned for.
std::string HostileAnswer()
{
    const std::string d = TestScreenScraperAnswers::DevId;
    const std::string dp = TestScreenScraperAnswers::DevPassword;
    const std::string u = TestScreenScraperAnswers::UserName;
    const std::string up = TestScreenScraperAnswers::UserPassword;
    return R"({"header":{"commandRequested":"https://x.invalid/a.php?devid=)" + d + "&devpassword=" + dp + "&ssid=" + u + "&sspassword=" + up + R"("},)"
           R"("response":{"ssuser":{"id":")" + u + R"(","note":")" + up + R"("},"serveurs":{"x":"1"},)"
           R"("jeu":{"id":"77","noms":[{"region":"wor","text":"Made Up"}],"medias":[)"
           R"({"type":"ss","url":"https://x.invalid/m.php?devid=)" + d + "&devpassword=" + dp + "&ssid=" + u + "&sspassword=" + up + R"j(&jeuid=77&media=ss(wor)","region":"wor"}],)j"
           R"("surprise":{"deep":[["see https://x.invalid/?sspassword=)" + up + R"(&k=v for details"]],"text":"ssid=)" + u + R"( and more"},)"
           R"("devid=)" + d + R"(":"a key that holds a parameter"}}})";
}

} // namespace

TEST_CASE("ScreenScraperRawStore::Scrub removes the account blocks and every credential parameter")
{
    const std::string answer = HostileAnswer();
    REQUIRE(TestScreenScraperAnswers::LeaksCredential(answer));

    const auto scrubbed = ScreenScraperRawStore::Scrub(answer);
    REQUIRE(scrubbed);
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(*scrubbed));
    CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(*scrubbed));
    CHECK(scrubbed->find("ssuser") == std::string::npos);
    CHECK(scrubbed->find("serveurs") == std::string::npos);
    CHECK(scrubbed->find("commandRequested") == std::string::npos);

    // What is wanted stays: the game, its names, and the media entry with its other parameters.
    const auto parsed = GenericData::JsonParser::Parse(*scrubbed);
    REQUIRE(parsed);
    const GenericData::JsonValue* game = parsed->Find("response")->Find("jeu");
    REQUIRE(game != nullptr);
    CHECK(game->Find("id")->AsString() == "77");
    CHECK(game->Find("noms")->Items()[0].Find("text")->AsString() == "Made Up");
    CHECK(game->Find("medias")->Items()[0].Find("url")->AsString() == "https://x.invalid/m.php?jeuid=77&media=ss(wor)");
    CHECK(game->Find("surprise")->Find("deep")->Items()[0].Items()[0].AsString() == "see https://x.invalid/?k=v for details");
    // The key that held a parameter is now empty text with a suffix or empty; either way the member survives.
    CHECK(game->Find("surprise")->Find("text")->AsString() == " and more");

    SUBCASE("scrubbing again changes nothing")
    {
        const auto again = ScreenScraperRawStore::Scrub(*scrubbed);
        REQUIRE(again);
        CHECK(*again == *scrubbed);
    }
}

TEST_CASE("ScreenScraperRawStore::Scrub also scrubs the made-up game answer")
{
    const auto scrubbed = ScreenScraperRawStore::Scrub(TestScreenScraperAnswers::GameInfo());
    REQUIRE(scrubbed);
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(*scrubbed));
    CHECK(scrubbed->find("\"12345\"") != std::string::npos);
}

TEST_CASE("ScreenScraperRawStore::Scrub keeps keys apart that become equal")
{
    const auto scrubbed = ScreenScraperRawStore::Scrub(R"({"response":{"a":{"devid=1":1,"sspassword=2":2}}})");
    REQUIRE(scrubbed);
    const auto parsed = GenericData::JsonParser::Parse(*scrubbed);
    REQUIRE(parsed);
    CHECK(parsed->Find("response")->Find("a")->Members().size() == 2);
}

TEST_CASE("ScreenScraperRawStore Save, Load and Path")
{
    TestFolder folder("RawStore");

    SUBCASE("the path")
    {
        const auto path = ScreenScraperRawStore::Path(folder.Path(), "snes", "12345");
        REQUIRE(path);
        CHECK(*path == folder.Path() / "ScreenScraperCache" / "Raw" / "snes" / "12345.json");
    }
    SUBCASE("ids that could leave the folder are refused")
    {
        CHECK_FALSE(ScreenScraperRawStore::Path(folder.Path(), "..", "1"));
        CHECK_FALSE(ScreenScraperRawStore::Path(folder.Path(), "snes", "../x"));
        CHECK_FALSE(ScreenScraperRawStore::Path(folder.Path(), "snes", ""));
        CHECK_FALSE(ScreenScraperRawStore::Path(folder.Path(), "sn/es", "1"));
        CHECK_FALSE(ScreenScraperRawStore::Path(folder.Path(), "snes", "1.json"));
        CHECK_FALSE(ScreenScraperRawStore::Save(folder.Path(), "snes", "a b", "{}"));
    }
    SUBCASE("saved bytes hold no credential, and Load returns them")
    {
        REQUIRE(ScreenScraperRawStore::Save(folder.Path(), "snes", "77", HostileAnswer()));
        const std::string bytes = AllBytes(folder.Path());
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(bytes));
        CHECK_FALSE(ScreenScraperUrl::HasCredentialParameter(bytes));
        const auto loaded = ScreenScraperRawStore::Load(folder.Path(), "snes", "77");
        REQUIRE(loaded);
        REQUIRE(loaded->has_value());
        CHECK(loaded->value().find("Made Up") != std::string::npos);
        CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(loaded->value()));
        // No temporary file is left behind.
        int files = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder.Path()))
            files += entry.is_regular_file() ? 1 : 0;
        CHECK(files == 1);
    }
    SUBCASE("saving again replaces the file")
    {
        REQUIRE(ScreenScraperRawStore::Save(folder.Path(), "snes", "5", R"({"response":{"jeu":{"id":"5","n":1}}})"));
        REQUIRE(ScreenScraperRawStore::Save(folder.Path(), "snes", "5", R"({"response":{"jeu":{"id":"5","n":2}}})"));
        const auto loaded = ScreenScraperRawStore::Load(folder.Path(), "snes", "5");
        REQUIRE(loaded);
        CHECK(loaded->value().find("\"n\":2") != std::string::npos);
    }
    SUBCASE("Load of a missing file is no value; a body that is not JSON writes nothing")
    {
        const auto missing = ScreenScraperRawStore::Load(folder.Path(), "snes", "404");
        REQUIRE(missing);
        CHECK_FALSE(missing->has_value());
        CHECK_FALSE(ScreenScraperRawStore::Save(folder.Path(), "snes", "6", "Erreur : quota"));
        CHECK_FALSE(std::filesystem::exists(folder.Path() / "ScreenScraperCache"));
    }
}

TEST_CASE("ScreenScraperRawStore::Scrub drops the hacks and roms lists of the game, and only of the game")
{
    const std::string answer = R"({"response":{"jeu":{"id":"5","hacks":[{"a":1}],"roms":[{"b":2},{"b":3}],"noms":[{"text":"Made Up"}]},)"
                               R"("other":{"hacks":"kept","roms":"kept"}}})";
    const auto scrubbed = ScreenScraperRawStore::Scrub(answer);
    REQUIRE(scrubbed);
    const auto parsed = GenericData::JsonParser::Parse(*scrubbed);
    REQUIRE(parsed);
    const GenericData::JsonValue* game = parsed->Find("response")->Find("jeu");
    REQUIRE(game != nullptr);
    CHECK(game->Find("hacks") == nullptr);
    CHECK(game->Find("roms") == nullptr);
    CHECK(game->Find("id")->AsString() == "5");
    CHECK(game->Find("noms") != nullptr);
    CHECK(parsed->Find("response")->Find("other")->Find("hacks")->AsString() == "kept");

    const auto again = ScreenScraperRawStore::Scrub(*scrubbed);
    REQUIRE(again);
    CHECK(*again == *scrubbed);
}
