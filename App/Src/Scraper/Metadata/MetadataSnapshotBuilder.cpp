#include "Scraper/Metadata/MetadataSnapshotBuilder.h"

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Scraper/Metadata/MetadataSourceOrder.h"
#include "Scraper/Scrape/ScrapeSlotCatalog.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;

std::expected<MetadataSnapshot, Error> MetadataSnapshotBuilder::Build(const GenericData::GDDocument& document, const ScrapeScopeRequest& request,
                                                                      const RetroSystemTable& table, const ScrapeCacheNames* cacheNames)
{
    if (request.scope == ScrapeScope::SystemImages)
        return std::unexpected(Error("Scrape Metadata has no system images scope"));
    std::expected<ScrapeSnapshot, Error> scrape = ScrapeSnapshotBuilder::Build(document, request, table, ScrapeSnapshotBuilder::Purpose::CacheFill, cacheNames);
    if (!scrape)
        return std::unexpected(scrape.error());

    const ScraperConfig* config = nullptr;
    for (const auto& child : document.Root()->Children())
        if (const auto* data = dynamic_cast<const ScraperData*>(child.get()))
            for (const auto& sub : data->Children())
                if (const auto* found = dynamic_cast<const ScraperConfig*>(sub.get()))
                    config = found;
    if (config == nullptr)
        return std::unexpected(Error("The project has no scraper configuration"));

    MetadataSnapshot snapshot;
    snapshot.scrape = std::move(*scrape);
    snapshot.projectSource = config->MetadataSource();
    snapshot.scrapeNames = config->ScrapeGameNames();
    snapshot.preferences = MetadataPreferences::From(snapshot.scrape.globalRegionPriority, config->MetadataLanguages());

    const std::vector<const ScraperSystemConfig*> configs = ScrapeSlotCatalog::Configs(*config);
    for (const ScrapeSystemWork& system : snapshot.scrape.systems)
    {
        ImageSource choice = snapshot.projectSource;
        for (const ScraperSystemConfig* systemConfig : configs)
        {
            if (systemConfig->MetadataSource() != ImageSource::Any && ScrapeSlotCatalog::Covers(*systemConfig, system.systemId))
            {
                choice = systemConfig->MetadataSource();
                break;
            }
        }
        snapshot.sourceOfSystem[system.systemId] = choice;
        for (const ScrapeGameWork& work : system.games)
        {
            const auto* game = dynamic_cast<const RetroGame*>(document.Find(work.gameId));
            if (game != nullptr)
                snapshot.states.emplace(work.gameId, MetadataGameState::Read(*game));
        }
    }
    return snapshot;
}

} // namespace RetroManager
