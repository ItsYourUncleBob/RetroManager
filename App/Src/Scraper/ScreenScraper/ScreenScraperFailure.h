#pragma once

#include <string>

#include "Scraper/ScreenScraper/ScreenScraperError.h"

namespace RetroManager
{

// Why a ScreenScraper call returned no answer. text is for people and logs: it never contains a credential or a URL query.
struct ScreenScraperFailure
{
    ScreenScraperError error = ScreenScraperError::Ok;
    // The HTTP status that was received, 0 when none was.
    int httpStatus = 0;
    std::string text;
};

} // namespace RetroManager
