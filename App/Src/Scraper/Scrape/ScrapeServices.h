#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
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

// Builds what a run needs from a project and keeps it alive for the run, in two parts:
//   * Create (main thread, no network): the cache folder, the empty stores, the names the cache already holds and the LaunchBox index (read from
//     its file; the first build of the index from Metadata.xml takes a few seconds). The run itself (ScrapeEngine, ScreenScraperCacheFill) takes
//     the lock on the cache and loads MediaCache.dat after that: this object only makes the empty stores, so that nothing is read before the
//     lock is held.
//   * ConnectScreenScraper (a worker thread, at the start of the run): the login, and the one request that asks ScreenScraper for the account's
//     limits. Nothing in this class asks the network on the main thread.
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
        // Set by tests: the developer id and password to send instead of the ones built into the program (and ScreenScraper counts as set up
        // whatever the build holds).
        std::optional<std::pair<std::string, std::string>> developerCredentials;
    };

    // An Error when the project has no scrape cache folder, or it does not exist. `loginStore` may be null (anonymous ScreenScraper); it and
    // `http` and `clock` must outlive the object. `cancel` may be null. Makes no network request.
    [[nodiscard]] static std::expected<std::unique_ptr<ScrapeServices>, GenericData::Error> Create(const GenericData::GDDocument& document,
                                                                                                   const RetroSystemTable& table,
                                                                                                   GenericData::GDHttpClient& http,
                                                                                                   GenericData::GDLoginStore* loginStore,
                                                                                                   ScreenScraperClock& clock,
                                                                                                   const std::atomic<bool>* cancel = nullptr,
                                                                                                   Options options = {});

    // The scrape cache folder of the project as an absolute path (a relative ScrapeCacheRoot is taken against the project's folder), or an Error
    // when the project has none. The folder need not exist.
    [[nodiscard]] static std::expected<std::filesystem::path, GenericData::Error> ResolveCacheRoot(const GenericData::GDDocument& document);

    // Reads the login and asks ScreenScraper for the account's limits (one request); on success ScreenScraperOn is true. A note says why not
    // otherwise. Blocking, network: a worker thread only. Call it once, before EngineInputs and CacheFillInputs are used by a run.
    void ConnectScreenScraper(const std::atomic<bool>* cancel = nullptr);

    const std::filesystem::path& CacheRoot() const { return m_cacheRoot; }
    // The media cache the run loaded and saved: for ScrapeResultApplier::Apply once the run is over.
    const MediaCacheStore& MediaCache() const { return *m_mediaCache; }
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
    ScrapeServices(GenericData::GDHttpClient& http, ScreenScraperClock& clock, GenericData::GDLoginStore* loginStore, Options options)
        : m_http(&http), m_loginStore(loginStore), m_options(std::move(options)), m_throttle(clock)
    {
    }

    GenericData::GDHttpClient* m_http;
    GenericData::GDLoginStore* m_loginStore;
    Options m_options;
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
