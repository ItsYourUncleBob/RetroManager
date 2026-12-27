#include "Scraper/Scrape/ScrapedNodes.h"

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDAddChildCommand.h"
#include "GDCreateCompleters.h"
#include "GDRegistry.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    return nullptr;
}

template <class T>
const T* FindChildConst(const GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (const T* found = dynamic_cast<const T*>(child.get()))
            return found;
    return nullptr;
}

} // namespace

ScrapedData* ScrapedNodes::ScrapedDataOf(GDItem& root)
{
    if (dynamic_cast<RetroProject*>(&root) == nullptr)
        return nullptr;
    GDItem* scraper = FindChild<ScraperData>(root);
    return scraper != nullptr ? FindChild<ScrapedData>(*scraper) : nullptr;
}

const ScrapedData* ScrapedNodes::ScrapedDataOf(const GDItem& root)
{
    if (dynamic_cast<const RetroProject*>(&root) == nullptr)
        return nullptr;
    const GDItem* scraper = FindChildConst<ScraperData>(root);
    return scraper != nullptr ? FindChildConst<ScrapedData>(*scraper) : nullptr;
}

GDItem* ScrapedNodes::SystemsOf(GDItem& root)
{
    if (dynamic_cast<RetroProject*>(&root) == nullptr)
        return nullptr;
    GDItem* games = FindChild<GamesData>(root);
    return games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
}

const GDItem* ScrapedNodes::SystemsOf(const GDItem& root)
{
    if (dynamic_cast<const RetroProject*>(&root) == nullptr)
        return nullptr;
    const GDItem* games = FindChildConst<GamesData>(root);
    return games != nullptr ? FindChildConst<RetroSystems>(*games) : nullptr;
}

RetroSystem* ScrapedNodes::FindRetroSystem(GDItem& systems, std::string_view systemId)
{
    for (const auto& child : systems.Children())
        if (auto* system = dynamic_cast<RetroSystem*>(child.get()))
            if (system->System() == systemId || (system->System().empty() && system->Name() == systemId))
                return system;
    return nullptr;
}

ScraperSystem* ScrapedNodes::FindScraperSystem(GDItem& scrapedData, const RetroSystem& system)
{
    for (const auto& child : scrapedData.Children())
        if (auto* scraped = dynamic_cast<ScraperSystem*>(child.get()))
            if (scraped->SystemRef().id == system.Id())
                return scraped;
    return nullptr;
}

const ScraperSystem* ScrapedNodes::FindScraperSystem(const GDItem& scrapedData, const RetroSystem& system)
{
    for (const auto& child : scrapedData.Children())
        if (const auto* scraped = dynamic_cast<const ScraperSystem*>(child.get()))
            if (scraped->SystemRef().id == system.Id())
                return scraped;
    return nullptr;
}

ScraperGame* ScrapedNodes::FindScraperGame(GDItem& scraperSystem, const UniqueId& gameId)
{
    for (const auto& child : scraperSystem.Children())
        if (auto* game = dynamic_cast<ScraperGame*>(child.get()))
            if (game->GameRef().id == gameId)
                return game;
    return nullptr;
}

const ScraperGame* ScrapedNodes::FindScraperGame(const GDItem& scraperSystem, const UniqueId& gameId)
{
    for (const auto& child : scraperSystem.Children())
        if (const auto* game = dynamic_cast<const ScraperGame*>(child.get()))
            if (game->GameRef().id == gameId)
                return game;
    return nullptr;
}

ScraperSystem* ScrapedNodes::FindOrCreateScraperSystem(GDDocument& document, GDTransaction& transaction, GDItem& scrapedData, const RetroSystem& system,
                                                       bool& created, std::string& problem)
{
    created = false;
    if (ScraperSystem* found = FindScraperSystem(scrapedData, system))
        return found;
    auto node = GDRegistry::Instance().Create<ScraperSystem>(CreateMode::New);
    node->SetName(scrapedData.MakeUniqueChildName(system.Name()));
    node->SetSystemRef(ObjectRef{system.Id(), nullptr});
    ScraperSystem* raw = node.get();
    GDCreateCompleters::Complete(*node, document, scrapedData);
    auto command = GDAddChildCommand::Create(scrapedData, std::move(node));
    if (!command)
    {
        problem = "a node could not be added: " + command.error().ToString();
        return nullptr;
    }
    transaction.Execute(std::move(*command));
    created = true;
    return raw;
}

ScraperGame* ScrapedNodes::FindOrCreateScraperGame(GDDocument& document, GDTransaction& transaction, ScraperSystem& scraperSystem, const UniqueId& gameId,
                                                   std::string_view gameName, bool& created, std::string& problem)
{
    created = false;
    if (ScraperGame* found = FindScraperGame(scraperSystem, gameId))
        return found;
    auto node = GDRegistry::Instance().Create<ScraperGame>(CreateMode::New);
    node->SetName(scraperSystem.MakeUniqueChildName(gameName.empty() ? std::string("Game") : std::string(gameName)));
    node->SetGameRef(ObjectRef{gameId, nullptr});
    ScraperGame* raw = node.get();
    GDCreateCompleters::Complete(*node, document, scraperSystem);
    auto command = GDAddChildCommand::Create(scraperSystem, std::move(node));
    if (!command)
    {
        problem = "a node could not be added: " + command.error().ToString();
        return nullptr;
    }
    transaction.Execute(std::move(*command));
    created = true;
    return raw;
}

} // namespace RetroManager
