#include "Scraper/Scrape/ScrapeServices.h"

#include <format>

#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Path.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/ScreenScraper/ScreenScraperAccount.h"
#include "Scraper/ScreenScraper/ScreenScraperDevCredentials.h"
#include "Scraper/ScreenScraper/ScreenScraperErrors.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<std::filesystem::path, Error> ScrapeServices::ResolveCacheRoot(const GenericData::GDDocument& document)
{
    const auto* project = dynamic_cast<const RetroProject*>(document.Root());
    if (project == nullptr)
        return std::unexpected(Error("The document is not a RetroManager project"));
    if (project->ScrapeCacheRoot().empty())
        return std::unexpected(Error("The project has no scrape cache folder: set ScrapeCacheRoot on the project first"));
    std::filesystem::path root = GenericData::Path::FromUtf8(project->ScrapeCacheRoot());
    const std::filesystem::path projectFolder = document.Path().parent_path();
    if (root.is_relative() && !projectFolder.empty())
        root = projectFolder / root;
    return root.lexically_normal();
}

std::expected<std::unique_ptr<ScrapeServices>, Error> ScrapeServices::Create(const GenericData::GDDocument& document, const RetroSystemTable& table, GenericData::GDHttpClient& http,
                                                                            GenericData::GDLoginStore* loginStore, ScreenScraperClock& clock,
                                                                            const std::atomic<bool>* cancel, Options options)
{
    auto resolved = ResolveCacheRoot(document);
    if (!resolved)
        return std::unexpected(resolved.error());
    const std::filesystem::path root = *resolved;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec))
        return std::unexpected(Error("The scrape cache folder does not exist", root));

    std::unique_ptr<ScrapeServices> services(new ScrapeServices(http, clock, loginStore, std::move(options)));
    services->m_cacheRoot = root;
    services->m_mediaCache = std::make_unique<MediaCacheStore>(root);
    services->m_screenScraperCache = std::make_unique<ScreenScraperCacheStore>(root);

    // The names the cache holds (separate stores, read only; the run loads its own under the lock).
    {
        MediaCacheStore media(root);
        if (const auto mediaLoaded = media.Load(); !mediaLoaded)
            services->m_notes.push_back("The existing cache names are not used: " + std::string(mediaLoaded.error().Message()));
        else
        {
            ScreenScraperCacheStore shards(root);
            services->m_cacheNames = ScrapeCacheNames::Build(table, media, shards);
        }
    }

    // The project's region priority (for LaunchBox's own ranking).
    std::vector<RegionEnum> regions;
    for (const auto& child : document.Root()->Children())
        if (const auto* scraper = dynamic_cast<const ScraperData*>(child.get()))
            for (const auto& sub : scraper->Children())
                if (const auto* config = dynamic_cast<const ScraperConfig*>(sub.get()))
                    for (const RegionEnum region : config->RegionPriority())
                        if (region != RegionEnum::Any)
                            regions.push_back(region);

    // LaunchBox: its index, when the data is there.
    const std::filesystem::path launchBoxFolder = LaunchBoxFiles::FolderOf(root);
    if (!LaunchBoxFiles::StatusOf(launchBoxFolder).usable)
        services->m_notes.push_back("LaunchBox is not used: its data has not been downloaded into the scrape cache");
    else
    {
        auto index = LaunchBoxImageIndexStore::Get(launchBoxFolder, LaunchBoxImageIndexStore::IndexFileOf(launchBoxFolder), nullptr, cancel);
        if (!index)
            services->m_notes.push_back("LaunchBox is not used: " + std::string(index.error().Message()));
        else
            services->m_launchBox = std::make_unique<LaunchBoxResolver>(index->index, regions);
    }

    return services;
}

void ScrapeServices::ConnectScreenScraper(const std::atomic<bool>* cancel)
{
    // Developer credentials: the program's own, or the ones a test gives.
    std::string devId;
    std::string devPassword;
    if (m_options.developerCredentials)
    {
        devId = m_options.developerCredentials->first;
        devPassword = m_options.developerCredentials->second;
    }
    else if (ScreenScraperDevCredentials::IsConfigured())
    {
        devId = ScreenScraperDevCredentials::DevId();
        devPassword = ScreenScraperDevCredentials::DevPassword();
    }
    if (devId.empty() || devPassword.empty())
    {
        m_notes.push_back("ScreenScraper is not used: this build has no developer credentials");
        return;
    }
    // The login (anonymous when there is none), then the account's limits from one UserInfo.
    std::optional<GenericData::GDLogin> login;
    if (m_loginStore != nullptr)
    {
        auto loaded = ScreenScraperAccount::Load(*m_loginStore);
        if (loaded)
            login = std::move(*loaded);
        else
            m_notes.push_back("The stored ScreenScraper login could not be read; ScreenScraper is used anonymously");
    }
    auto client = std::make_unique<ScreenScraperClient>(*m_http, ScreenScraperAccount::MakeCredentials(login, devId, devPassword));
    auto info = client->UserInfo(cancel);
    if (!info)
    {
        m_notes.push_back(std::format("ScreenScraper is not used: {}", ScreenScraperErrors::Describe(info.error().error)));
        return;
    }
    m_userInfo = *info;
    m_throttle.Configure(*info);
    if (m_options.userThreadCap > 0)
        m_throttle.SetUserThreadCap(m_options.userThreadCap);
    m_client = std::move(client);
}

ScrapeEngineInputs ScrapeServices::EngineInputs()
{
    ScrapeEngineInputs inputs;
    inputs.http = m_http;
    inputs.screenScraper = m_client.get();
    inputs.throttle = &m_throttle;
    if (m_client != nullptr)
    {
        inputs.screenScraperMaxThreads = m_userInfo.maxThreads;
        inputs.screenScraperRequestsPerMinute = m_userInfo.requestsPerMinute;
    }
    inputs.launchBox = m_launchBox.get();
    inputs.mediaCache = m_mediaCache.get();
    inputs.screenScraperCache = m_screenScraperCache.get();
    inputs.cacheRoot = m_cacheRoot;
    return inputs;
}

ScreenScraperCacheFillInputs ScrapeServices::CacheFillInputs()
{
    ScreenScraperCacheFillInputs inputs;
    inputs.screenScraper = m_client.get();
    inputs.throttle = &m_throttle;
    inputs.screenScraperMaxThreads = m_userInfo.maxThreads;
    inputs.screenScraperRequestsPerMinute = m_userInfo.requestsPerMinute;
    inputs.screenScraperCache = m_screenScraperCache.get();
    inputs.cacheRoot = m_cacheRoot;
    return inputs;
}

} // namespace RetroManager
