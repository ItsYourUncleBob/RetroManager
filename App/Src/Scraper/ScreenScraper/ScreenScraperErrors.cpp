#include "Scraper/ScreenScraper/ScreenScraperErrors.h"

#include <string>

#include "StringUtil.h"

namespace RetroManager
{

namespace
{

bool Has(const std::string& lowerBody, std::string_view word)
{
    return lowerBody.find(word) != std::string::npos;
}

} // namespace

ScreenScraperError ScreenScraperErrors::Classify(int httpStatus, std::string_view body)
{
    const std::string text = GenericData::StringUtil::ToLowerAscii(body);
    switch (httpStatus)
    {
    case 401:
        // 401 is also how the server says it is closed to accounts of this level.
        if (Has(text, "ferm") || Has(text, "closed"))
            return ScreenScraperError::ApiClosed;
        return ScreenScraperError::AuthFailed;
    case 403:
        return ScreenScraperError::AuthFailed;
    case 423:
        return ScreenScraperError::ApiClosed;
    case 426:
        return ScreenScraperError::SoftwareNameBlacklisted;
    case 429:
        return ScreenScraperError::ThreadLimit;
    case 430:
        return ScreenScraperError::DailyQuotaExceeded;
    case 431:
        return ScreenScraperError::TooManyUnrecognized;
    default:
        break;
    }

    // The words are the French and English ones seen in plain-text answers; the order is that of the old tool.
    if (Has(text, "non trouv"))
        return ScreenScraperError::NotFound;
    if (Has(text, "blacklist"))
        return ScreenScraperError::SoftwareNameBlacklisted;
    if (Has(text, "quota"))
        return ScreenScraperError::DailyQuotaExceeded;
    if (Has(text, "ferm") || Has(text, "closed"))
        return ScreenScraperError::ApiClosed;
    if (Has(text, "devid") || Has(text, "login") || Has(text, "password"))
        return ScreenScraperError::AuthFailed;
    if (Has(text, "erreur") || Has(text, "error"))
        return ScreenScraperError::ParseError;

    if (httpStatus == 0 || httpStatus >= 500)
        return ScreenScraperError::Network;
    return ScreenScraperError::ParseError;
}

bool ScreenScraperErrors::IsTransient(ScreenScraperError error)
{
    switch (error)
    {
    case ScreenScraperError::Network:
    case ScreenScraperError::ThreadLimit:
    case ScreenScraperError::ApiClosed:
    case ScreenScraperError::TooManyUnrecognized:
    case ScreenScraperError::ParseError:
        return true;
    default:
        return false;
    }
}

std::string_view ScreenScraperErrors::Describe(ScreenScraperError error)
{
    switch (error)
    {
    case ScreenScraperError::Ok: return "ok";
    case ScreenScraperError::Network: return "no answer from ScreenScraper";
    case ScreenScraperError::AuthFailed: return "ScreenScraper refused the login";
    case ScreenScraperError::NotFound: return "game not found";
    case ScreenScraperError::ThreadLimit: return "too many simultaneous or per-minute requests";
    case ScreenScraperError::DailyQuotaExceeded: return "daily request quota reached";
    case ScreenScraperError::TooManyUnrecognized: return "too many requests for unrecognised games";
    case ScreenScraperError::ApiClosed: return "ScreenScraper is closed to this account for now";
    case ScreenScraperError::SoftwareNameBlacklisted: return "ScreenScraper refused the software name";
    case ScreenScraperError::ParseError: return "unexpected answer from ScreenScraper";
    case ScreenScraperError::Cancelled: return "cancelled";
    }
    return "unknown error";
}

} // namespace RetroManager
