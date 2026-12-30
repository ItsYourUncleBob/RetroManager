#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Mix/MixData.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixTransform.h"
#include "Data/Mix/MixDisplay.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDDocument.h"
#include "Import/Legacy/LegacyReport.h"
#include "Systems/RetroSystemTable.h"
#include "UniqueId.h"

namespace RetroManager
{

// What the stages of a conversion share: the project being built (not yet in a document's root until the end), the fixed containers, the maps from old
// ids to the new objects, the references that can only be set when everything exists, and the report.
struct LegacyContext
{
    LegacyContext(const RetroSystemTable& systemTable, LegacyReport& legacyReport) : table(systemTable), report(legacyReport) {}

    // What is known of a system of the new project while its games and scraper games are converted.
    struct SystemState
    {
        RetroSystem* system = nullptr;
        ScraperSystem* scraperSystem = nullptr;
        // ROM path (normalised for lookup) to the first game that has it.
        std::unordered_map<std::string, RetroGame*> byPath;
        // The same by lower-case path; built when the first exact lookup misses.
        std::unordered_map<std::string, std::vector<RetroGame*>> byLowerPath;
        bool lowerBuilt = false;
        std::vector<RetroGame*> games;
    };

    const RetroSystemTable& table;
    LegacyReport& report;

    std::unique_ptr<GenericData::GDDocument> document;
    std::unique_ptr<RetroProject> project;
    GamesConfig* gamesConfig = nullptr;
    RetroSystems* systems = nullptr;
    ScraperConfig* scraperConfig = nullptr;
    ScrapedData* scrapedData = nullptr;
    MixData* mixData = nullptr;
    MixMediaSources* mixSources = nullptr;
    Destinations* destinations = nullptr;

    // Old UniqueId of a source / a media configuration or source / a mix, to the new object's id.
    std::unordered_map<std::uint64_t, GenericData::UniqueId> sourceIds;
    std::unordered_map<std::uint64_t, GenericData::UniqueId> configIds;
    std::unordered_map<std::uint64_t, GenericData::UniqueId> mixIds;
    std::vector<std::pair<MixLayer*, std::uint64_t>> layerMediaRefs;
    std::vector<std::pair<ScraperGameMixConfig*, std::uint64_t>> gameMixRefs;

    // System id to its state.
    std::unordered_map<std::string, SystemState> systemStates;
};

} // namespace RetroManager
