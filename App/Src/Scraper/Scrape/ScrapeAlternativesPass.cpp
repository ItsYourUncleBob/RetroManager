#include "Scraper/Scrape/ScrapeAlternativesPass.h"

#include <map>
#include <string>
#include <utility>

#include "Scraper/Media/AlternativeSlotCheck.h"
#include "Scraper/Scrape/RunAlternativeReader.h"

namespace RetroManager
{

namespace
{

// Where a game slot of the snapshot is.
struct SlotPlace
{
    const ScrapeSystemWork* system = nullptr;
    const ScrapeGameWork* game = nullptr;
    const ScrapeSlot* slot = nullptr;
};

std::string KeyOf(const GenericData::UniqueId& game, const GenericData::UniqueId& slot)
{
    return game.ToString() + "\n" + slot.ToString();
}

bool MakesNode(const ScrapeSlotResult& result)
{
    if (result.isSystemSlot || !result.hasRecord)
        return false;
    if (result.outcome != ScrapeOutcome::Downloaded && result.outcome != ScrapeOutcome::FromCache && result.outcome != ScrapeOutcome::Seeded)
        return false;
    const MediaSource source = result.record.Source();
    return source != MediaSource::Local && source != MediaSource::Pixelcade;
}

} // namespace

void ScrapeAlternativesPass::Run(const ScrapeSnapshot& snapshot, ScrapeCacheAccess& cache, const LaunchBoxResolver* launchBox, ScrapeRunResult& run)
{
    std::map<std::string, SlotPlace> places;
    for (const ScrapeSystemWork& system : snapshot.systems)
        for (const ScrapeGameWork& game : system.games)
            for (const ScrapeSlot& slot : game.slots)
                places.emplace(KeyOf(game.gameId, slot.slotId), SlotPlace{&system, &game, &slot});

    RunAlternativeReader reader(cache, launchBox);
    for (ScrapeSlotResult& result : run.slots)
    {
        if (!MakesNode(result))
            continue;
        const auto found = places.find(KeyOf(result.gameId, result.slotId));
        if (found == places.end())
            continue;
        const SlotPlace& place = found->second;

        AlternativeSlotQuery query;
        query.cacheId = place.system->platform;
        query.systemId = place.system->systemId;
        query.launchBoxNames = &place.system->launchBoxNames;
        query.isArcade = place.system->isArcade;
        query.cacheName = place.game->cacheName;
        query.gameName = place.game->name;
        query.romPath = place.game->romPath;
        // The node mirrors the record, so the record is the picture the slot shows.
        query.currentUrl = result.record.sourceUrl.text;
        query.currentCrc = result.record.crc.text;
        query.currentLocation = result.record.storageLocation.text;
        // The types of the chain, its own first, each once, with the source setting of the first level that has the type.
        for (const ScrapeCandidate& candidate : place.slot->chain)
        {
            if (candidate.kind != ScrapeCandidate::Kind::GameMedia)
                continue;
            bool seen = false;
            for (const AlternativeSlotQuery::TypeSource& type : query.types)
                seen = seen || type.type == candidate.gameType;
            if (!seen)
                query.types.push_back({candidate.gameType, candidate.source});
        }
        result.hasAlternatives = AlternativeSlotCheck::Evaluate(query, reader).any;
        result.alternativesKnown = true;
    }
}

} // namespace RetroManager
