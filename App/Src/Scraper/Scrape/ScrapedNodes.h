#pragma once

#include <string>
#include <string_view>

#include "GDDocument.h"
#include "GDItem.h"
#include "GDTransaction.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;
class RetroSystem;
class ScrapedData;
class ScraperGame;
class ScraperSystem;

// Where the scraped nodes of a project are, and the one way they are created (ScraperSystem under ScrapedData, ScraperGame under it): the
// scrape applier and the media selection both use it, so a game scraped by hand gets the same nodes as a scraped one. Main thread.
class ScrapedNodes
{
public:
    ScrapedNodes() = delete;

    // The fixed containers, or null in a document that is not a project.
    [[nodiscard]] static ScrapedData* ScrapedDataOf(GenericData::GDItem& root);
    [[nodiscard]] static const ScrapedData* ScrapedDataOf(const GenericData::GDItem& root);
    // The RetroSystems container under GamesData.
    [[nodiscard]] static GenericData::GDItem* SystemsOf(GenericData::GDItem& root);
    [[nodiscard]] static const GenericData::GDItem* SystemsOf(const GenericData::GDItem& root);

    // The RetroSystem with this system-table id (a system with no id is found by its name).
    [[nodiscard]] static RetroSystem* FindRetroSystem(GenericData::GDItem& systems, std::string_view systemId);
    // The system's scraped node / the game's scraped node, or null.
    [[nodiscard]] static ScraperSystem* FindScraperSystem(GenericData::GDItem& scrapedData, const RetroSystem& system);
    [[nodiscard]] static const ScraperSystem* FindScraperSystem(const GenericData::GDItem& scrapedData, const RetroSystem& system);
    [[nodiscard]] static ScraperGame* FindScraperGame(GenericData::GDItem& scraperSystem, const GenericData::UniqueId& gameId);
    [[nodiscard]] static const ScraperGame* FindScraperGame(const GenericData::GDItem& scraperSystem, const GenericData::UniqueId& gameId);

    // The node, created through the transaction when it is missing (`created` tells). Null, with the reason in `problem`, when it cannot be.
    [[nodiscard]] static ScraperSystem* FindOrCreateScraperSystem(GenericData::GDDocument& document, GenericData::GDTransaction& transaction,
                                                                  GenericData::GDItem& scrapedData, const RetroSystem& system, bool& created,
                                                                  std::string& problem);
    [[nodiscard]] static ScraperGame* FindOrCreateScraperGame(GenericData::GDDocument& document, GenericData::GDTransaction& transaction,
                                                              ScraperSystem& scraperSystem, const GenericData::UniqueId& gameId, std::string_view gameName,
                                                              bool& created, std::string& problem);
};

} // namespace RetroManager
