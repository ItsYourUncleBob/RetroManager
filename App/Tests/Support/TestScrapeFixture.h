#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/LaunchBox/LaunchBoxResolver.h"
#include "Scraper/Scrape/ScrapeEngine.h"
#include "Scraper/Scrape/ScrapeSnapshot.h"
#include "Scraper/ScreenScraper/ScreenScraperClient.h"
#include "Scraper/ScreenScraper/ScreenScraperFakeClock.h"
#include "Scraper/ScreenScraper/ScreenScraperThrottle.h"
#include "Support/TestImportProject.h"
#include "Support/TestScrapeHttp.h"

namespace RetroManagerTests
{

// A made-up project and everything a scrape needs around it: a document with systems snes and nes, a scraper configuration, a scrape cache
// folder with the made-up LaunchBox data, a ScreenScraper client with fake credentials behind a fake clock, and an HTTP client that answers by URL.
// Everything is in temp folders and goes away with the object.
class TestScrapeFixture
{
public:
    explicit TestScrapeFixture(const std::string& name);
    ~TestScrapeFixture();

    // --- the project ---
    TestImportProject project;
    RetroManager::RetroSystemTable table;
    RetroManager::RetroSystem* snes = nullptr;
    RetroManager::RetroSystem* nes = nullptr;
    RetroManager::ScraperConfig* config = nullptr;
    RetroManager::ScraperSystemConfig* systemConfig = nullptr;
    RetroManager::ScraperGameConfig* gameConfig = nullptr;
    std::filesystem::path cacheRoot;

    RetroManager::RetroGame* AddGame(const std::string& name, RetroManager::RetroSystem* system = nullptr, bool included = true);
    RetroManager::ScraperGameMediaConfig* AddSlot(const std::string& name, RetroManager::GameImageMediaType type, RetroManager::ImageSource source);
    // A fallback level under a slot.
    RetroManager::ScraperGameMediaFallback* AddGameFallback(RetroManager::GameMediaSourceConfig& slot, const std::string& name, RetroManager::GameImageMediaType type,
                                                            RetroManager::ImageSource source);
    RetroManager::ScraperSystemMediaFallback* AddSystemFallback(RetroManager::GameMediaSourceConfig& slot, const std::string& name,
                                                                RetroManager::SystemImageMediaType type, RetroManager::ImageSource source);
    RetroManager::StaticFileFallback* AddStaticFallback(RetroManager::GameMediaSourceConfig& slot, const std::string& name, const std::filesystem::path& file);
    RetroManager::ScraperSystemMediaConfig* AddSystemSlot(const std::string& name, RetroManager::SystemImageMediaType type, RetroManager::ImageSource source);
    void SetRegionPriority(const std::vector<RetroManager::RegionEnum>& regions);

    // --- the run ---
    TestScrapeHttp http;
    RetroManager::ScreenScraperFakeClock clock;
    RetroManager::ScreenScraperThrottle throttle{clock};
    std::unique_ptr<RetroManager::ScreenScraperClient> screenScraper;
    std::unique_ptr<RetroManager::LaunchBoxResolver> launchBox;
    std::unique_ptr<RetroManager::MediaCacheStore> media;
    std::unique_ptr<RetroManager::ScreenScraperCacheStore> shards;

    // The ScreenScraper client with the fake credentials and a throttle that allows `threads` at a time and no per-minute limit.
    void UseScreenScraper(int threads = 4, long long requestsToday = 100, long long perDay = 20000);
    void NoScreenScraper();
    // The made-up LaunchBox data written into the cache and its index built.
    void UseLaunchBox();
    void NoLaunchBox();
    // The routes of the made-up answers: user info, the game of the made-up answer for any query, the media and the system list.
    void RouteScreenScraperAnswers();
    // The 16:16 PNG every image URL answers with unless told otherwise.
    void RouteLaunchBoxImages();

    [[nodiscard]] RetroManager::ScrapeEngineInputs Inputs();
    [[nodiscard]] RetroManager::ScrapeSnapshot Snapshot(const RetroManager::ScrapeScopeRequest& request = {});
    // A run with the given number of workers, no sleeping between attempts.
    [[nodiscard]] RetroManager::ScrapeRunResult Run(const RetroManager::ScrapeSnapshot& snapshot, int workers = 1, const std::atomic<bool>* cancel = nullptr,
                                                    RetroManager::ScrapeProgressSink* sink = nullptr);
    [[nodiscard]] static RetroManager::ScrapeEngineOptions Options(int workers);

    // Counts of the results by outcome.
    [[nodiscard]] static std::size_t Count(const RetroManager::ScrapeRunResult& run, RetroManager::ScrapeOutcome outcome);
    // The result of a slot of a game, or null.
    [[nodiscard]] static const RetroManager::ScrapeSlotResult* Find(const RetroManager::ScrapeRunResult& run, const std::string& game, const std::string& slot);

    // A shard entry of a found game with one box-2D media of the world region (crc AABBCCDD, png).
    [[nodiscard]] static RetroManager::ScreenScraperCacheGame ShardEntryWithBox(const std::string& game, const std::string& gameId, const std::string& systemId);

    // A reloaded copy of the stores as they are on disk.
    [[nodiscard]] std::size_t RecordsOnDisk() const;

    std::atomic<bool> neverCancel{false};

private:
    RetroManager::ScreenScraperUserInfo m_userInfo;
    std::unique_ptr<RetroManager::ScreenScraperClient> m_client;
};

} // namespace RetroManagerTests
