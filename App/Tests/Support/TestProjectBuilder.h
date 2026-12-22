#pragma once

#include <filesystem>
#include <memory>

#include "Data/Destinations/Destination.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixLayer.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDDocument.h"

namespace RetroManagerTests
{

// How much of every property the built project sets.
enum class TestProjectMode
{
    Small,         // meaningful, obviously made-up values: the committed SmallProject
    EveryProperty  // every plain property of every object set to a non-default value
};

// Builds a complete project in code: both modes contain every concrete data class, with all references set and
// deterministic ids, so the same mode always writes the same files.
class TestProjectBuilder
{
public:
    // The built objects the tests look at.
    struct Parts
    {
        RetroManager::RetroProject* project = nullptr;
        RetroManager::RetroSystem* snes = nullptr;
        RetroManager::RetroSystem* nes = nullptr;
        RetroManager::RetroGame* quest = nullptr;
        RetroManager::RetroGame* racer = nullptr;
        RetroManager::RetroGame* puzzle = nullptr;
        RetroManager::ScraperSystem* scrapedSnes = nullptr;
        RetroManager::ScraperSystem* scrapedNes = nullptr;
        RetroManager::ScraperGame* scrapedQuest = nullptr;
        RetroManager::ScraperGameMediaConfig* boxSlot = nullptr;
        RetroManager::MixImage* mix = nullptr;
        RetroManager::MixLayer* logoLayer = nullptr;
        RetroManager::MixLayer* backgroundLayer = nullptr;
        RetroManager::Destination* cabinet = nullptr;
    };

    explicit TestProjectBuilder(TestProjectMode mode);

    GenericData::GDDocument& Document() { return *m_document; }
    const Parts& Items() const { return m_parts; }

    // Saves the document as <folder>/<name>.gddata.json (and the own files beside it); fails the current test on an error.
    void Save(const std::filesystem::path& folder, const std::string& name);

private:
    std::unique_ptr<GenericData::GDDocument> m_document;
    Parts m_parts;
};

} // namespace RetroManagerTests
