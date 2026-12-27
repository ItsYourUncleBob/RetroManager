#include <ostream>

#include <doctest/doctest.h>

#include "Scraper/ScreenScraper/ScreenScraperErrors.h"

using namespace RetroManager;

TEST_CASE("ScreenScraperErrors::Classify: the HTTP status names the problem")
{
    CHECK(ScreenScraperErrors::Classify(401, "") == ScreenScraperError::AuthFailed);
    CHECK(ScreenScraperErrors::Classify(403, "") == ScreenScraperError::AuthFailed);
    CHECK(ScreenScraperErrors::Classify(401, "API fermee pour les non-membres") == ScreenScraperError::ApiClosed);
    CHECK(ScreenScraperErrors::Classify(423, "") == ScreenScraperError::ApiClosed);
    CHECK(ScreenScraperErrors::Classify(426, "") == ScreenScraperError::SoftwareNameBlacklisted);
    CHECK(ScreenScraperErrors::Classify(429, "") == ScreenScraperError::ThreadLimit);
    CHECK(ScreenScraperErrors::Classify(430, "") == ScreenScraperError::DailyQuotaExceeded);
    CHECK(ScreenScraperErrors::Classify(431, "") == ScreenScraperError::TooManyUnrecognized);
    // A status wins over the words in the body.
    CHECK(ScreenScraperErrors::Classify(429, "Erreur : quota") == ScreenScraperError::ThreadLimit);
}

TEST_CASE("ScreenScraperErrors::Classify: HTTP 200 and 404 with a text body")
{
    CHECK(ScreenScraperErrors::Classify(404, "Erreur : Rom/Iso/Dossier non trouv\xC3\xA9""e !") == ScreenScraperError::NotFound);
    CHECK(ScreenScraperErrors::Classify(200, "Erreur : Jeu non trouv\xC3\xA9 !") == ScreenScraperError::NotFound);
    CHECK(ScreenScraperErrors::Classify(200, "Software BLACKLISTED") == ScreenScraperError::SoftwareNameBlacklisted);
    CHECK(ScreenScraperErrors::Classify(200, "Votre quota de scrape est atteint") == ScreenScraperError::DailyQuotaExceeded);
    CHECK(ScreenScraperErrors::Classify(200, "API closed for non-members") == ScreenScraperError::ApiClosed);
    CHECK(ScreenScraperErrors::Classify(200, "Fermeture de l'API") == ScreenScraperError::ApiClosed);
    CHECK(ScreenScraperErrors::Classify(200, "Erreur de login : verifier vos identifiants") == ScreenScraperError::AuthFailed);
    CHECK(ScreenScraperErrors::Classify(200, "Problem with devid") == ScreenScraperError::AuthFailed);
    CHECK(ScreenScraperErrors::Classify(200, "Erreur inconnue") == ScreenScraperError::ParseError);
    CHECK(ScreenScraperErrors::Classify(200, "<html>garbage</html>") == ScreenScraperError::ParseError);
}

TEST_CASE("ScreenScraperErrors::Classify: no status and server errors are network failures")
{
    CHECK(ScreenScraperErrors::Classify(0, "") == ScreenScraperError::Network);
    CHECK(ScreenScraperErrors::Classify(500, "") == ScreenScraperError::Network);
    CHECK(ScreenScraperErrors::Classify(503, "bad gateway") == ScreenScraperError::Network);
    CHECK(ScreenScraperErrors::Classify(404, "") == ScreenScraperError::ParseError);
}

TEST_CASE("ScreenScraperErrors::IsTransient")
{
    for (const ScreenScraperError error : {ScreenScraperError::Network, ScreenScraperError::ThreadLimit, ScreenScraperError::ApiClosed,
                                            ScreenScraperError::TooManyUnrecognized, ScreenScraperError::ParseError})
        CHECK_MESSAGE(ScreenScraperErrors::IsTransient(error), ScreenScraperErrors::Describe(error));
    for (const ScreenScraperError error : {ScreenScraperError::Ok, ScreenScraperError::NotFound, ScreenScraperError::AuthFailed,
                                            ScreenScraperError::DailyQuotaExceeded, ScreenScraperError::SoftwareNameBlacklisted,
                                            ScreenScraperError::Cancelled})
        CHECK_MESSAGE(!ScreenScraperErrors::IsTransient(error), ScreenScraperErrors::Describe(error));
}

TEST_CASE("ScreenScraperErrors::Describe has a phrase for every error")
{
    for (int i = 0; i <= static_cast<int>(ScreenScraperError::Cancelled); ++i)
        CHECK_FALSE(ScreenScraperErrors::Describe(static_cast<ScreenScraperError>(i)).empty());
}
