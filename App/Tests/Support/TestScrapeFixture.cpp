#include "Support/TestScrapeFixture.h"

#include <doctest/doctest.h>

#include <fstream>

#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "GDRegistry.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Scraper/ScreenScraper/ScreenScraperUrl.h"
#include "Support/TestLaunchBoxData.h"
#include "Support/TestPng.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestValues.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

namespace
{

// The systems of the fixture: snes is ScreenScraper's system 4 and has the LaunchBox platform of the made-up data.
constexpr const char* TableText = R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
 {"Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Category": "Console", "ScreenScraperId": 4, "LaunchBoxNames": ["Test Console"], "Extensions": [".sfc", ".zip"]},
 {"Id": "nes", "CacheId": 17, "DisplayName": "Nintendo", "Category": "Console", "ScreenScraperId": 3, "LaunchBoxNames": ["Other Console"], "Extensions": [".nes", ".zip"]}
]})";

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    FAIL("a child is missing under " << parent.Name());
    return nullptr;
}

template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

std::string PngText(int width, int height)
{
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

} // namespace

TestScrapeFixture::TestScrapeFixture(const std::string& name) : project(name), table(*RetroSystemTable::LoadText(TableText))
{
    cacheRoot = project.Root() / "cache";
    std::filesystem::create_directories(cacheRoot);
    auto* root = dynamic_cast<RetroProject*>(project.Document().Root());
    REQUIRE(root != nullptr);
    root->SetScrapeCacheRoot("cache");
    snes = project.AddSystem("snes");
    nes = project.AddSystem("nes");
    auto* scraper = FindChild<ScraperData>(*root);
    config = FindChild<ScraperConfig>(*scraper);
    systemConfig = Make<ScraperSystemConfig>(*config, "All Systems");
    gameConfig = Make<ScraperGameConfig>(*systemConfig, "Games");
    media = std::make_unique<MediaCacheStore>(cacheRoot);
    shards = std::make_unique<ScreenScraperCacheStore>(cacheRoot);
}

TestScrapeFixture::~TestScrapeFixture()
{
    LaunchBoxImageIndexStore::Clear();
}

RetroGame* TestScrapeFixture::AddGame(const std::string& name, RetroSystem* system, bool included)
{
    RetroSystem* target = system != nullptr ? system : snes;
    RetroGame* game = project.AddGame(target, name, "./" + name + ".sfc", included);
    game->SetCrc32("AABB0011");
    return game;
}

ScraperGameMediaConfig* TestScrapeFixture::AddSlot(const std::string& name, GameImageMediaType type, ImageSource source)
{
    auto* slot = Make<ScraperGameMediaConfig>(*gameConfig, name);
    slot->SetMediaType(type);
    slot->SetSource(source);
    return slot;
}

ScraperGameMediaFallback* TestScrapeFixture::AddGameFallback(GameMediaSourceConfig& slot, const std::string& name, GameImageMediaType type, ImageSource source)
{
    auto* fallback = Make<ScraperGameMediaFallback>(slot, name);
    fallback->SetMediaType(type);
    fallback->SetSource(source);
    return fallback;
}

ScraperSystemMediaFallback* TestScrapeFixture::AddSystemFallback(GameMediaSourceConfig& slot, const std::string& name, SystemImageMediaType type,
                                                                 ImageSource source)
{
    auto* fallback = Make<ScraperSystemMediaFallback>(slot, name);
    fallback->SetMediaType(type);
    fallback->SetSource(source);
    return fallback;
}

StaticFileFallback* TestScrapeFixture::AddStaticFallback(GameMediaSourceConfig& slot, const std::string& name, const std::filesystem::path& file)
{
    auto* fallback = Make<StaticFileFallback>(slot, name);
    fallback->SetMediaFile(file.generic_string());
    return fallback;
}

ScraperSystemMediaConfig* TestScrapeFixture::AddSystemSlot(const std::string& name, SystemImageMediaType type, ImageSource source)
{
    auto* slot = Make<ScraperSystemMediaConfig>(*systemConfig, name);
    slot->SetMediaType(type);
    slot->SetSource(source);
    return slot;
}

void TestScrapeFixture::SetRegionPriority(const std::vector<RegionEnum>& regions)
{
    config->RegionPriorityMutable() = regions;
}

void TestScrapeFixture::UseScreenScraper(int threads, long long requestsToday, long long perDay)
{
    m_userInfo = ScreenScraperUserInfo{};
    m_userInfo.valid = true;
    m_userInfo.maxThreads = threads;
    m_userInfo.requestsPerMinute = 0;
    m_userInfo.maxRequestsPerDay = perDay;
    m_userInfo.requestsToday = requestsToday;
    throttle.Configure(m_userInfo);
    screenScraper = std::make_unique<ScreenScraperClient>(http, TestScreenScraperAnswers::Credentials());
}

void TestScrapeFixture::NoScreenScraper()
{
    screenScraper.reset();
}

void TestScrapeFixture::UseLaunchBox()
{
    TestLaunchBoxData::Write(LaunchBoxFiles::FolderOf(cacheRoot));
    LaunchBoxImageIndexStore::Clear();
    const std::filesystem::path folder = LaunchBoxFiles::FolderOf(cacheRoot);
    auto index = LaunchBoxImageIndexStore::Get(folder, LaunchBoxImageIndexStore::IndexFileOf(folder), nullptr, nullptr);
    REQUIRE(index.has_value());
    launchBox = std::make_unique<LaunchBoxResolver>(index->index, config->RegionPriority());
}

void TestScrapeFixture::NoLaunchBox()
{
    launchBox.reset();
}

void TestScrapeFixture::RouteScreenScraperAnswers()
{
    http.Route("ssuserInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::UserInfo()));
    http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::GameInfo()));
    http.Route("systemesListe.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::SystemList()));
    http.Route("mediaJeu.php", TestScrapeHttp::Answer(200, PngText(32, 24)));
    http.Route("mediaSysteme.php", TestScrapeHttp::Answer(200, PngText(48, 48)));
}

void TestScrapeFixture::RouteLaunchBoxImages()
{
    http.Route("images.launchbox-app.com", TestScrapeHttp::Answer(200, PngText(16, 16)));
}

ScrapeEngineInputs TestScrapeFixture::Inputs()
{
    ScrapeEngineInputs inputs;
    inputs.http = &http;
    inputs.screenScraper = screenScraper.get();
    inputs.throttle = &throttle;
    inputs.screenScraperMaxThreads = m_userInfo.maxThreads;
    inputs.launchBox = launchBox.get();
    inputs.mediaCache = media.get();
    inputs.screenScraperCache = shards.get();
    inputs.cacheRoot = cacheRoot;
    return inputs;
}

ScrapeSnapshot TestScrapeFixture::Snapshot(const ScrapeScopeRequest& request)
{
    auto snapshot = ScrapeSnapshotBuilder::Build(project.Document(), request, table);
    REQUIRE_MESSAGE(snapshot.has_value(), std::string(snapshot ? "" : snapshot.error().Message()));
    return std::move(*snapshot);
}

ScrapeEngineOptions TestScrapeFixture::Options(int workers)
{
    ScrapeEngineOptions options;
    options.workerThreads = workers;
    options.gameInfoBackoffMs = 0;
    options.downloadBackoffMs = 0;
    options.saveEveryChanges = 1000000;
    options.saveEverySeconds = 3600;
    return options;
}

ScrapeRunResult TestScrapeFixture::Run(const ScrapeSnapshot& snapshot, int workers, const std::atomic<bool>* cancel, ScrapeProgressSink* sink)
{
    ScrapeEngine engine(Inputs(), Options(workers));
    auto run = engine.Run(snapshot, cancel != nullptr ? *cancel : neverCancel, sink);
    REQUIRE_MESSAGE(run.has_value(), std::string(run ? "" : run.error().Message()));
    return std::move(*run);
}

std::size_t TestScrapeFixture::Count(const ScrapeRunResult& run, ScrapeOutcome outcome)
{
    std::size_t count = 0;
    for (const ScrapeSlotResult& slot : run.slots)
        if (slot.outcome == outcome)
            ++count;
    return count;
}

const ScrapeSlotResult* TestScrapeFixture::Find(const ScrapeRunResult& run, const std::string& game, const std::string& slot)
{
    for (const ScrapeSlotResult& result : run.slots)
        if (result.gameName == game && result.slotName == slot)
            return &result;
    return nullptr;
}

ScreenScraperCacheGame TestScrapeFixture::ShardEntryWithBox(const std::string& game, const std::string& gameId, const std::string& systemId)
{
    ScreenScraperCacheGame entry;
    entry.gameName = CacheString(game);
    entry.gameId = CacheString(gameId);
    entry.systemeId = CacheString(systemId);
    entry.lastFetched = QtDateTime::NowLocal();
    entry.found = true;
    ScreenScraperCacheMedia media;
    media.type = CacheString("box-2D");
    media.parent = CacheString("jeu");
    media.region = CacheString("wor");
    media.crc = CacheString("AABBCCDD");
    media.format = CacheString("png");
    media.fileSize = 1234;
    entry.medias.push_back(media);
    return entry;
}

std::size_t TestScrapeFixture::RecordsOnDisk() const
{
    MediaCacheStore reloaded(cacheRoot);
    if (!reloaded.Load())
        return 0;
    return reloaded.Size();
}

} // namespace RetroManagerTests
