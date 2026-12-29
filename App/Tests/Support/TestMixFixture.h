#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "Color.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/Mix/ScraperStaticImageConfig.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "GDImage.h"
#include "Support/TestImportProject.h"

namespace RetroManagerTests
{

// A made-up saved project for the mix tests: systems snes and nes, a scraper configuration with one game configuration, scraped games with images in
// a scrape cache folder (plain colour PNGs), and helpers that build mixes with layers and sources. Everything is in a temp folder that goes away
// with the object.
class TestMixFixture
{
public:
    explicit TestMixFixture(const std::string& name);

    TestImportProject project;
    RetroManager::RetroSystem* snes = nullptr;
    RetroManager::RetroSystem* nes = nullptr;
    RetroManager::ScraperSystemConfig* systemConfig = nullptr;
    RetroManager::ScraperGameConfig* gameConfig = nullptr;
    std::filesystem::path cacheRoot;

    [[nodiscard]] std::filesystem::path ProjectFolder() const { return project.Root(); }
    [[nodiscard]] GenericData::GDDocument& Document() { return project.Document(); }

    // A game of the system (snes by default) with the ROM "./<name>.sfc", and its scraped node.
    RetroManager::RetroGame* AddGame(const std::string& name, RetroManager::RetroSystem* system = nullptr);
    RetroManager::ScraperGame* ScrapedOf(const RetroManager::RetroGame& game);

    // A slot of the game configuration.
    RetroManager::ScraperGameMediaConfig* AddSlot(const std::string& name, RetroManager::GameImageMediaType type);
    // A MixGameMediaSource under the mix sources container (shared), or embedded in a layer.
    RetroManager::MixGameMediaSource* AddSharedGameSource(const std::string& name, RetroManager::GameImageMediaType type);
    RetroManager::MixGameMediaSource* AddEmbeddedGameSource(RetroManager::MixLayer& layer, const std::string& name, RetroManager::GameImageMediaType type);
    RetroManager::MixSystemMediaSource* AddSharedSystemSource(const std::string& name, RetroManager::SystemImageMediaType type);
    RetroManager::ScraperStaticImageConfig* AddStaticImage(const std::string& name, const std::string& path);

    // The video or manual the slot shows for the game: a file with these bytes in the cache and a scraped node (ScreenScraper) for the slot. Returns the file.
    std::filesystem::path GiveGameFile(const RetroManager::RetroGame& game, const RetroManager::GameMediaSourceConfig& slot, RetroManager::GameImageMediaType type,
                                        const std::string& extension, const std::string& bytes);
    // The image the slot shows for the game: a plain colour PNG in the cache and a scraped node for the slot. Returns the file.
    std::filesystem::path GiveGameImage(const RetroManager::RetroGame& game, const RetroManager::GameMediaSourceConfig& slot,
                                        RetroManager::GameImageMediaType type, int width, int height, GenericData::Color colour);
    // A scraped node of the slot for the game that points at an existing file of the cache (many games can share one file: for measurements).
    void GiveSharedGameImage(const RetroManager::RetroGame& game, const RetroManager::GameMediaSourceConfig& slot, RetroManager::GameImageMediaType type,
                             const std::string& location);
    // The system's own image of a type.
    std::filesystem::path GiveSystemImage(const RetroManager::RetroSystem& system, RetroManager::SystemImageMediaType type, int width, int height,
                                          GenericData::Color colour);
    // A colour PNG anywhere.
    static std::filesystem::path WritePng(const std::filesystem::path& file, int width, int height, GenericData::Color colour);

    RetroManager::MixImage* AddMix(const std::string& name, int width, int height);
    RetroManager::MixImageFallback* AddFallback(RetroManager::MixImage& mix, const std::string& name, int width, int height);
    // A layer under a mix, a fallback or another layer; `media` refers to the source (may be null).
    RetroManager::MixLayer* AddLayer(GenericData::GDItem& parent, const std::string& name, const GenericData::GDItem* media = nullptr);
    RetroManager::ScraperGameMixConfig* AddMixConfig(const std::string& name, const std::string& outputTag, const RetroManager::MixImage* mix);

private:
    RetroManager::ScraperSystem* ScrapedSystemOf(const RetroManager::RetroSystem& system);
    GenericData::GDItem* m_scrapedData = nullptr;
    GenericData::GDItem* m_mixData = nullptr;
    GenericData::GDItem* m_mixSources = nullptr;
};

} // namespace RetroManagerTests
