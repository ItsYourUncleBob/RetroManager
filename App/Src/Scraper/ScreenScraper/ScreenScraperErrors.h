#pragma once

#include <string_view>

#include "Scraper/ScreenScraper/ScreenScraperError.h"

namespace RetroManager
{

// What the error values mean. No instances.
class ScreenScraperErrors
{
public:
    ScreenScraperErrors() = delete;

    // Best-effort classification of a failed call from the HTTP status (0: none received) and the body. A status that names the
    // problem wins; otherwise the body text is searched (case ignored) for the words ScreenScraper uses, because it sometimes answers
    // HTTP 200 with a plain-text error instead of a status or JSON. The match is a heuristic: ScreenScraper's wording is not specified.
    [[nodiscard]] static ScreenScraperError Classify(int httpStatus, std::string_view body);

    // True for a failure that may well succeed if simply tried again. A transient error is never cached or taken as "this game has no
    // ScreenScraper data" (the answer is per game: that would silently drop ScreenScraper for every media slot of the game).
    // Ok and NotFound are answers, not failures. AuthFailed, SoftwareNameBlacklisted and DailyQuotaExceeded cannot be fixed by retrying;
    // Cancelled is the user's own choice. None of those is transient.
    [[nodiscard]] static bool IsTransient(ScreenScraperError error);

    // A short English phrase, such as "daily request quota reached".
    [[nodiscard]] static std::string_view Describe(ScreenScraperError error);
};

} // namespace RetroManager
