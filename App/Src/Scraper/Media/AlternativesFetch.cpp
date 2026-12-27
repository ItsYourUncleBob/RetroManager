#include "Scraper/Media/AlternativesFetch.h"

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

} // namespace

std::expected<ScrapeSnapshot, Error> AlternativesFetch::MakeSnapshot(const GDDocument& document, const RetroSystemTable& table, const RetroGame& game,
                                                                    const UniqueId& slotId, const std::filesystem::path& romFolder)
{
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveGame(game, false);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this game"));
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::Games;
    request.gameIds.push_back(game.Id());
    request.slotId = slotId;
    request.romFolder = romFolder;
    return ScrapeSnapshotBuilder::Build(document, request, table, ScrapeSnapshotBuilder::Purpose::Alternatives);
}

std::expected<ScrapeSnapshot, Error> AlternativesFetch::MakeSnapshotForSystem(const GDDocument& document, const RetroSystemTable& table,
                                                                             const RetroSystem& system, const UniqueId& slotId)
{
    ScrapedSlotResolver resolver(document);
    const ResolvedSlots resolved = resolver.ResolveSystem(system, false);
    const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId);
    if (slot == nullptr || !slot->isSystemSlot)
        return std::unexpected(Error("The slot does not apply to this system"));
    ScrapeScopeRequest request;
    request.scope = ScrapeScope::SystemImages;
    request.systemId = SystemIdOf(system);
    request.slotId = slotId;
    return ScrapeSnapshotBuilder::Build(document, request, table, ScrapeSnapshotBuilder::Purpose::Alternatives);
}

AlternativesFetchResult AlternativesFetch::Summarize(const GDDocument& document, const RetroSystemTable& table, const ScrapeRunResult& run,
                                                    const MediaCacheStore& cache, const RetroGame* game, const RetroSystem* system, const UniqueId& slotId)
{
    AlternativesFetchResult result;
    result.added = run.alternatives;
    result.counts = run.counts;
    result.cancelled = run.cancelled;
    result.notes = run.notes;
    ScrapedSlotResolver resolver(document);
    if (game != nullptr)
    {
        const ResolvedSlots resolved = resolver.ResolveGame(*game, true);
        if (const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId))
            result.picturesInCache = AlternativesCollector::ForGameSlot(cache, table, resolved, *slot).size();
    }
    else if (system != nullptr)
    {
        const ResolvedSlots resolved = resolver.ResolveSystem(*system, true);
        if (const ResolvedSlot* slot = ScrapedSlotResolver::Find(resolved, slotId))
            result.picturesInCache = AlternativesCollector::ForSystemSlot(cache, table, resolved, *slot).size();
    }
    result.hasAlternatives = result.picturesInCache > 1;
    return result;
}

std::expected<ScrapeSnapshot, Error> ReevaluateBestMatches::MakeSnapshot(const GDDocument& document, const RetroSystemTable& table,
                                                                        const ScrapeScopeRequest& request)
{
    return ScrapeSnapshotBuilder::Build(document, request, table, ScrapeSnapshotBuilder::Purpose::Reevaluate);
}

std::expected<ScrapeApplyReport, Error> ReevaluateBestMatches::Apply(GDDocument& document, GDCommandStack& stack, const ScrapeRunResult& run,
                                                                    const MediaCacheStore& cache)
{
    return ScrapeResultApplier::Apply(document, stack, run, cache, "Re-evaluate Best Matches");
}

} // namespace RetroManager
