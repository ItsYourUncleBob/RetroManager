#pragma once

namespace RetroManager
{

// Every way a ScreenScraper call can end other than with an answer. They are kept apart because the caller reacts to each
// differently: DailyQuotaExceeded switches ScreenScraper off for the rest of the run, ThreadLimit backs off and retries,
// NotFound is a normal miss that may be remembered (see ScreenScraperErrors::IsTransient).
enum class ScreenScraperError
{
    Ok,
    // No answer at all: name, connection, TLS, timeout, or a server error status.
    Network,
    // The developer or the user login was refused.
    AuthFailed,
    // A well-formed answer saying there is no such game: a valid miss, not a failure.
    NotFound,
    // Too many simultaneous requests, or too many in a minute (HTTP 429).
    ThreadLimit,
    // The account's requests for the day are used up (HTTP 430).
    DailyQuotaExceeded,
    // Too many requests for games ScreenScraper did not recognise (HTTP 431).
    TooManyUnrecognized,
    // "API fermee": the server is closed to this kind of account under load.
    ApiClosed,
    // The software name is refused (HTTP 426).
    SoftwareNameBlacklisted,
    // The answer was not the JSON that was expected.
    ParseError,
    Cancelled
};

} // namespace RetroManager
