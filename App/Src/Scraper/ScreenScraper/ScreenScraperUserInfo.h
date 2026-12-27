#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// The limits of the account, from ssuserInfos.php. The account's name and id are deliberately not kept.
struct ScreenScraperUserInfo
{
    // The answer held an ssuser block.
    bool valid = false;
    // Simultaneous requests allowed (at least 1).
    int maxThreads = 1;
    // 0: the account reports no limit.
    int requestsPerMinute = 0;
    // 0: the account reports no limit.
    std::int64_t maxRequestsPerDay = 0;
    // Requests counted against today's limit when the answer was made.
    std::int64_t requestsToday = 0;
    // Requests that failed (did not find anything) today, and the daily limit of those; 0 when not reported.
    std::int64_t requestsFailedToday = 0;
    std::int64_t maxFailedRequestsPerDay = 0;
    // The account's level ("niveau"), 0 when not reported.
    int level = 0;
    // Download speed limit in KB/s, 0 when not reported.
    int maxDownloadSpeed = 0;
    // The preferred region ("wor", "eu" ...), empty when not set.
    std::string favouriteRegion;
};

} // namespace RetroManager
