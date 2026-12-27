#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Error.h"
#include "GDDocument.h"
#include "GDHttpClient.h"
#include "GDLoginStore.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Scrape/ScrapeCacheNames.h"
#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/Scrape/ScreenScraperCacheFill.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperClock.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Builds what a run needs from a project (main thread; the building may take a moment: the LaunchBox index is read, ScreenScraper is asked for
// the account's limits once) and keeps it alive for the run. The run itself (ScrapeEngine, ScreenScraperCacheFill) takes the lock on the cache
// and loads MediaCache.dat after that: this object only makes the empty stores, so that nothing is read before the lock is held.
//
// Failures that do not stop a run are reported in `Notes()` and turn that source off: LaunchBox when its index is not usable, ScreenScraper
// when the developer credentials are not built in, the account's limits cannot be read, or the login is refused.
class ScrapeServices
{
public:
    struct Options
    {
        // The throttle's cap on simultaneous requests; 0: the account's own limit.
        int userThreadCap = 0;
    };

    // An Error when the project has no scrape cache folder, or it does not exist. `loginStore` may be null (anonymous ScreenScraper).
    // `cancel` may be null. `clock` must outlive the object.
    [[nodiscard]] static std::expected<std::unique_ptr<ScrapeServices>, GenericData::Error> Create(const GenericData::GDDocument& document,
                                                                                                   const RetroSystemTable& table,
                                                                                                   GenericData::GDHttpClient& http,
                                                                                                   GenericData::GDLoginStore* loginStore,
                                                                                                   ScreenScraperClock& clock,
                                                                                                   const std::atomic<bool>* cancel = nullptr,
                                                                                                   Options options = {});

    const std::filesystem::path& CacheRoot() const { return m_cacheRoot; }
    const std::vector<std::string>& Notes() const { return m_notes; }
    bool LaunchBoxOn() const { return m_launchBox != nullptr; }
    bool ScreenScraperOn() const { return m_client != nullptr; }
    // The account's limits as read (valid only when ScreenScraperOn).
    const ScreenScraperUserInfo& UserInfo() const { return m_userInfo; }

    // The names the cache already holds, read when the services were made (a read-only look, before any run takes the lock). Pass its address to
    // ScrapeSnapshotBuilder::Build so that a game is stored under the name the cache knows it by. Empty when the cache could not be read.
    const ScrapeCacheNames& CacheNames() const { return m_cacheNames; }

    // The inputs of a scrape and of a cache fill, pointing into this object.
    [[nodiscard]] ScrapeEngineInputs EngineInputs();
    [[nodiscard]] ScreenScraperCacheFillInputs CacheFillInputs();

    ScrapeServices(const ScrapeServices&) = delete;
    ScrapeServices& operator=(const ScrapeServices&) = delete;

private:
    ScrapeServices(GenericData::GDHttpClient& http, ScreenScraperClock& clock) : m_http(&http), m_throttle(clock) {}

    GenericData::GDHttpClient* m_http;
    std::filesystem::path m_cacheRoot;
    std::vector<std::string> m_notes;
    std::unique_ptr<MediaCacheStore> m_mediaCache;
    std::unique_ptr<ScreenScraperCacheStore> m_screenScraperCache;
    std::unique_ptr<LaunchBoxResolver> m_launchBox;
    std::unique_ptr<ScreenScraperClient> m_client;
    ScreenScraperThrottle m_throttle;
    ScrapeCacheNames m_cacheNames;
    ScreenScraperUserInfo m_userInfo;
};

} // namespace RetroManager
