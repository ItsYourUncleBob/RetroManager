#include "Scraper/Media/MediaCacheVerifier.h"

#include <chrono>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Scraper/Cache/CachePlatforms.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Scrape/ScrapeServices.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

std::expected<VerifyResult, Error> MediaCacheVerifier::Verify(const std::filesystem::path& cacheRoot, const RetroSystemTable& table,
                                                              const std::atomic<bool>& cancel)
{
    const auto started = std::chrono::steady_clock::now();
    std::error_code ec;
    if (cacheRoot.empty() || !std::filesystem::is_directory(cacheRoot, ec))
        return std::unexpected(Error("The scrape cache folder does not exist", cacheRoot));
    auto lock = ScrapeCacheLock::Acquire(cacheRoot);
    if (!lock)
        return std::unexpected(lock.error());
    MediaCacheStore store(cacheRoot);
    if (auto loaded = store.Load(); !loaded)
        return std::unexpected(loaded.error());

    VerifyResult result;
    std::vector<std::uint64_t> doomed;
    for (const auto& [id, record] : store.Records())
    {
        if (cancel.load())
        {
            result.cancelled = true;
            break;
        }
        ++result.checked;
        const std::optional<std::string> systemId = CachePlatforms::SystemIdOf(table, record.platform);
        VerifySystemCounts& counts = result.systems[systemId ? *systemId : std::string("_other")];
        ++counts.checked;
        if (record.isPeekedOnly)
        {
            ++result.keptPeeked;
            continue;
        }
        const bool absolute = ScrapeCachePaths::IsAbsoluteLocation(record.storageLocation.text);
        if (!absolute && !systemId)
        {
            // The folder of a system the table does not know cannot be told; only a file that is surely there is not an issue.
            ++result.keptUnknownPlatform;
            continue;
        }
        const std::filesystem::path file = ScrapeCachePaths::ResolveStorageLocation(cacheRoot, systemId ? *systemId : std::string(), record.storageLocation.text);
        if (!record.storageLocation.text.empty() && std::filesystem::is_regular_file(file, ec))
            continue;
        if (absolute)
        {
            ++result.keptInPlaceMissing;
            continue;
        }
        doomed.push_back(id);
    }
    if (result.cancelled)
    {
        result.checked = 0;
        result.systems.clear();
        result.keptPeeked = result.keptInPlaceMissing = result.keptUnknownPlatform = 0;
    }
    else
    {
        for (const std::uint64_t id : doomed)
        {
            const MediaRecord* record = store.GetRecord(id);
            if (record == nullptr)
                continue;
            const std::optional<std::string> systemId = CachePlatforms::SystemIdOf(table, record->platform);
            ++result.systems[systemId ? *systemId : std::string("_other")].removed;
            store.RemoveRecord(id);
            result.removedIds.push_back(id);
        }
        result.removed = doomed.size();
        if (auto saved = store.SaveIfDirty(); !saved)
            return std::unexpected(saved.error());
    }
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return result;
}

std::vector<MissingNode> MediaCacheVerifier::FindNodesWithMissingFiles(const GDDocument& document)
{
    std::vector<MissingNode> missing;
    const GDItem* root = document.Root();
    const ScrapedData* scrapedData = root != nullptr ? ScrapedNodes::ScrapedDataOf(*root) : nullptr;
    auto cacheRoot = ScrapeServices::ResolveCacheRoot(document);
    if (scrapedData == nullptr || !cacheRoot)
        return missing;
    std::error_code ec;
    const auto fileOf = [&](const std::string& systemId, const std::string& location) {
        return ScrapeCachePaths::ResolveStorageLocation(*cacheRoot, systemId, location);
    };
    for (const auto& systemChild : scrapedData->Children())
    {
        const auto* scraperSystem = dynamic_cast<const ScraperSystem*>(systemChild.get());
        if (scraperSystem == nullptr)
            continue;
        const auto* retroSystem = dynamic_cast<const RetroSystem*>(document.Find(scraperSystem->SystemRef().id));
        const std::string systemId = retroSystem != nullptr ? (retroSystem->System().empty() ? std::string(retroSystem->Name()) : retroSystem->System()) : std::string();
        for (const auto& child : scraperSystem->Children())
        {
            if (const auto* media = dynamic_cast<const ScraperSystemMedia*>(child.get()))
            {
                if (!media->StorageLocation().empty() && !std::filesystem::is_regular_file(fileOf(systemId, media->StorageLocation()), ec))
                    missing.push_back({media->Id(), scraperSystem->Id(), systemId, std::string(), media->StorageLocation(), true});
            }
            else if (const auto* scraperGame = dynamic_cast<const ScraperGame*>(child.get()))
            {
                for (const auto& gameChild : scraperGame->Children())
                    if (const auto* gameMedia = dynamic_cast<const ScraperGameMedia*>(gameChild.get()))
                        if (!gameMedia->StorageLocation().empty() && !std::filesystem::is_regular_file(fileOf(systemId, gameMedia->StorageLocation()), ec))
                            missing.push_back({gameMedia->Id(), scraperGame->Id(), systemId, scraperGame->CacheName(), gameMedia->StorageLocation(), false});
            }
        }
    }
    return missing;
}

} // namespace RetroManager
