#pragma once

namespace RetroManager
{

// Where the progress display reads how busy ScreenScraper is right now: one cheap, thread-safe call. The throttle is the source. The run
// hands the source to its sink when it starts and takes it back (the sink keeps a last copy) before it ends, so the sink never reads a
// source that is gone.
class ScreenScraperLiveSource
{
public:
    struct Numbers
    {
        // Requests in flight now.
        int inFlight = 0;
        // The number of simultaneous requests allowed now (the account's limit, or the lower cap of the user).
        int threadLimit = 0;
        // What the account allows (equal to threadLimit when the user set no lower cap).
        int accountThreads = 0;
        // The most requests in flight at once since the counters were reset (the start of the run).
        int peakInFlight = 0;
        // The permits given since the counters were reset.
        long long requestsMade = 0;
        // The requests left today, or -1 when there is no daily limit.
        long long dailyRemaining = -1;
    };

    virtual ~ScreenScraperLiveSource() = default;
    [[nodiscard]] virtual Numbers Live() const = 0;
};

} // namespace RetroManager
