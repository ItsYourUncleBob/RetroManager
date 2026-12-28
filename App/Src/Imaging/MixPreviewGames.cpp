#include "Imaging/MixPreviewGames.h"

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Imaging/MixPlanBuilder.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

const ScraperSystem* ScrapedSystemOf(const GDDocument& document, const UniqueId& systemId)
{
    const auto* system = dynamic_cast<const RetroSystem*>(document.Find(systemId));
    const GDItem* root = document.Root();
    const ScrapedData* scraped = root != nullptr ? ScrapedNodes::ScrapedDataOf(*root) : nullptr;
    if (system == nullptr || scraped == nullptr)
        return nullptr;
    return ScrapedNodes::FindScraperSystem(*scraped, *system);
}

} // namespace

std::vector<MixPreviewGame> MixPreviewGames::GamesOf(const GDDocument& document, const UniqueId& systemId)
{
    std::vector<MixPreviewGame> games;
    const ScraperSystem* scraped = ScrapedSystemOf(document, systemId);
    if (scraped == nullptr)
        return games;
    for (const auto& child : scraped->Children())
    {
        const auto* game = dynamic_cast<const ScraperGame*>(child.get());
        const auto* retro = game != nullptr ? dynamic_cast<const RetroGame*>(document.Find(game->GameRef().id)) : nullptr;
        if (retro != nullptr)
            games.push_back({retro->Id(), std::string(retro->Name())});
    }
    return games;
}

std::vector<MixPreviewSystem> MixPreviewGames::Systems(const GDDocument& document)
{
    std::vector<MixPreviewSystem> systems;
    const GDItem* root = document.Root();
    const GDItem* container = root != nullptr ? ScrapedNodes::SystemsOf(*root) : nullptr;
    if (container == nullptr)
        return systems;
    for (const auto& child : container->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        const std::size_t count = GamesOf(document, system->Id()).size();
        if (count == 0)
            continue;
        MixPreviewSystem entry;
        entry.systemId = system->Id();
        entry.name = std::string(system->Name());
        entry.tableId = system->System().empty() ? entry.name : system->System();
        entry.games = count;
        systems.push_back(std::move(entry));
    }
    return systems;
}

UniqueId MixPreviewGames::SystemOf(const GDDocument& document, const UniqueId& gameId)
{
    const auto* game = dynamic_cast<const RetroGame*>(document.Find(gameId));
    const auto* system = game != nullptr ? dynamic_cast<const RetroSystem*>(game->Owner()) : nullptr;
    return system != nullptr ? system->Id() : UniqueId();
}

UniqueId MixPreviewGames::InitialGame(const GDDocument& document, MixPlanBuilder& builder, const MixImage& mix)
{
    UniqueId first;
    std::size_t tried = 0;
    for (const MixPreviewSystem& system : Systems(document))
    {
        for (const MixPreviewGame& game : GamesOf(document, system.systemId))
        {
            if (first.IsNull())
                first = game.gameId;
            if (tried++ >= MaxInitialScan)
                return first;
            const auto* retro = dynamic_cast<const RetroGame*>(document.Find(game.gameId));
            if (retro != nullptr && builder.Build(mix, retro).HasActiveLevel())
                return game.gameId;
        }
    }
    return first;
}

UniqueId MixPreviewGames::Neighbour(const std::vector<MixPreviewGame>& games, const UniqueId& current, bool next)
{
    if (games.empty())
        return {};
    std::size_t index = games.size();
    for (std::size_t i = 0; i < games.size(); ++i)
        if (games[i].gameId == current)
        {
            index = i;
            break;
        }
    if (index == games.size())
        return next ? games.front().gameId : games.back().gameId;
    if (next)
        return index + 1 < games.size() ? games[index + 1].gameId : UniqueId();
    return index > 0 ? games[index - 1].gameId : UniqueId();
}

} // namespace RetroManager
