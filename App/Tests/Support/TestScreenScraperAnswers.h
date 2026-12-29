#pragma once

#include <string>

#include "Scraper/ScreenScraper/ScreenScraperCredentials.h"

namespace RetroManagerTests
{

// Made-up ScreenScraper answers and made-up credentials for the tests. The credential values are recognisable on purpose: a test that
// looks for a leak searches for them.
class TestScreenScraperAnswers
{
public:
    TestScreenScraperAnswers() = delete;

    static constexpr const char* DevId = "FAKEDEVID7";
    static constexpr const char* DevPassword = "FAKEDEVPW8";
    static constexpr const char* UserName = "FAKEUSER9";
    static constexpr const char* UserPassword = "FAKEUSERPW6";

    static RetroManager::ScreenScraperCredentials Credentials();
    // True when the text holds one of the four fake values.
    static bool LeaksCredential(const std::string& text);

    // The request line the server echoes in the header of every answer, with the credentials in it.
    static std::string EchoedCommand();
    // ssuserInfos.php: 4 threads, 60 a minute, 20000 a day, 120 used.
    static std::string UserInfo();
    // jeuInfos.php of a made-up game with two names, five media entries (one a system entry, one multi-support) and the account blocks.
    static std::string GameInfo();
    // jeuInfos.php of the same made-up game with a video, a normalized video and a manual ("manuel") of the sizes given (the text of the "size" field; empty: the answer states none).
    static std::string GameInfoWithFiles(const std::string& videoSize, const std::string& manualSize);
    // systemesListe.php with two systems, names as an object.
    static std::string SystemList();
};

} // namespace RetroManagerTests
