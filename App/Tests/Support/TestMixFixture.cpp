#include "Support/TestMixFixture.h"

#include <fstream>

#include <doctest/doctest.h>

#include "Data/Mix/MixData.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "GDImageOps.h"
#include "GDPngEncoder.h"
#include "GDRegistry.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Support/TestValues.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

namespace
{

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    FAIL("a child is missing under " << parent.Name());
    return nullptr;
}

template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

} // namespace

TestMixFixture::TestMixFixture(const std::string& name) : project(name)
{
    cacheRoot = project.Root() / "cache";
    std::filesystem::create_directories(cacheRoot);
    auto* root = dynamic_cast<RetroProject*>(project.Document().Root());
    REQUIRE(root != nullptr);
    root->SetScrapeCacheRoot("cache");
    snes = project.AddSystem("snes");
    nes = project.AddSystem("nes");
    auto* scraper = FindChild<ScraperData>(*root);
    auto* config = FindChild<ScraperConfig>(*scraper);
    systemConfig = Make<ScraperSystemConfig>(*config, "All Systems");
    gameConfig = Make<ScraperGameConfig>(*systemConfig, "Games");
    m_scrapedData = FindChild<ScrapedData>(*scraper);
    m_mixData = FindChild<MixData>(*scraper);
    m_mixSources = FindChild<MixMediaSources>(*m_mixData);
}

RetroGame* TestMixFixture::AddGame(const std::string& name, RetroSystem* system)
{
    RetroSystem* target = system != nullptr ? system : snes;
    RetroGame* game = project.AddGame(target, name, "./" + name + ".sfc", true);
    ScraperSystem* scrapedSystem = ScrapedSystemOf(*target);
    auto* scraped = Make<ScraperGame>(*scrapedSystem, name);
    TestValues::SetReference(*scraped, "Game", *game);
    TestValues::SetText(*scraped, "CacheName", name);
    return game;
}

ScraperSystem* TestMixFixture::ScrapedSystemOf(const RetroSystem& system)
{
    for (const auto& child : m_scrapedData->Children())
        if (auto* found = dynamic_cast<ScraperSystem*>(child.get()); found != nullptr && found->SystemRef().id == system.Id())
            return found;
    auto* created = Make<ScraperSystem>(*m_scrapedData, std::string(system.Name()));
    TestValues::SetReference(*created, "System", system);
    return created;
}

ScraperGame* TestMixFixture::ScrapedOf(const RetroGame& game)
{
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    REQUIRE(system != nullptr);
    ScraperSystem* scrapedSystem = ScrapedSystemOf(*system);
    for (const auto& child : scrapedSystem->Children())
        if (auto* found = dynamic_cast<ScraperGame*>(child.get()); found != nullptr && found->GameRef().id == game.Id())
            return found;
    FAIL("the game has no scraped node");
    return nullptr;
}

ScraperGameMediaConfig* TestMixFixture::AddSlot(const std::string& name, GameImageMediaType type)
{
    auto* slot = Make<ScraperGameMediaConfig>(*gameConfig, name);
    slot->SetMediaType(type);
    return slot;
}

MixGameMediaSource* TestMixFixture::AddSharedGameSource(const std::string& name, GameImageMediaType type)
{
    auto* source = Make<MixGameMediaSource>(*m_mixSources, name);
    source->SetMediaType(type);
    return source;
}

MixGameMediaSource* TestMixFixture::AddEmbeddedGameSource(MixLayer& layer, const std::string& name, GameImageMediaType type)
{
    auto* source = Make<MixGameMediaSource>(layer, name);
    source->SetMediaType(type);
    return source;
}

MixSystemMediaSource* TestMixFixture::AddSharedSystemSource(const std::string& name, SystemImageMediaType type)
{
    auto* source = Make<MixSystemMediaSource>(*m_mixSources, name);
    source->SetMediaType(type);
    return source;
}

ScraperStaticImageConfig* TestMixFixture::AddStaticImage(const std::string& name, const std::string& path)
{
    auto* fixed = Make<ScraperStaticImageConfig>(*m_mixData, name);
    fixed->SetImagePath(path);
    return fixed;
}

std::filesystem::path TestMixFixture::WritePng(const std::filesystem::path& file, int width, int height, Color colour)
{
    std::filesystem::create_directories(file.parent_path());
    auto image = GDImageOps::Create(width, height, colour);
    REQUIRE(image);
    REQUIRE(GDPngEncoder::EncodeToFile(*image, file).has_value());
    return file;
}

std::filesystem::path TestMixFixture::GiveGameImage(const RetroGame& game, const GameMediaSourceConfig& slot, GameImageMediaType type, int width, int height,
                                                    Color colour)
{
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    REQUIRE(system != nullptr);
    ScraperGame* scraped = ScrapedOf(game);
    const std::string location = std::string(game.Name()) + "/" + std::string(slot.Name()) + ".png";
    const std::filesystem::path file = WritePng(cacheRoot / std::string(system->Name()) / location, width, height, colour);
    for (const auto& child : scraped->Children())
        if (auto* node = dynamic_cast<ScraperGameMedia*>(child.get()); node != nullptr && node->ConfigRefRef().id == slot.Id())
        {
            node->SetStorageLocation(location);
            return file;
        }
    auto* node = Make<ScraperGameMedia>(*scraped, std::string(slot.Name()));
    node->SetMediaType(type);
    node->SetSource(MediaSource::LaunchBox);
    node->SetStorageLocation(location);
    TestValues::SetReference(*node, "ConfigRef", slot);
    return file;
}

std::filesystem::path TestMixFixture::GiveGameFile(const RetroGame& game, const GameMediaSourceConfig& slot, GameImageMediaType type, const std::string& extension,
                                                   const std::string& bytes)
{
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    REQUIRE(system != nullptr);
    ScraperGame* scraped = ScrapedOf(game);
    const std::string location = std::string(game.Name()) + "/" + std::string(slot.Name()) + "." + extension;
    const std::filesystem::path file = cacheRoot / std::string(system->Name()) / location;
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
    auto* node = Make<ScraperGameMedia>(*scraped, std::string(slot.Name()));
    node->SetMediaType(type);
    node->SetSource(MediaSource::ScreenScraper);
    node->SetStorageLocation(location);
    node->SetFileSize(bytes.size());
    TestValues::SetReference(*node, "ConfigRef", slot);
    return file;
}

void TestMixFixture::GiveSharedGameImage(const RetroGame& game, const GameMediaSourceConfig& slot, GameImageMediaType type, const std::string& location)
{
    ScraperGame* scraped = ScrapedOf(game);
    auto* node = Make<ScraperGameMedia>(*scraped, std::string(slot.Name()));
    node->SetMediaType(type);
    node->SetSource(MediaSource::LaunchBox);
    node->SetStorageLocation(location);
    TestValues::SetReference(*node, "ConfigRef", slot);
}

std::filesystem::path TestMixFixture::GiveSystemImage(const RetroSystem& system, SystemImageMediaType type, int width, int height, Color colour)
{
    ScraperSystem* scrapedSystem = ScrapedSystemOf(system);
    const std::string location = "System" + std::to_string(static_cast<int>(type)) + ".png";
    const std::filesystem::path file = WritePng(cacheRoot / std::string(system.Name()) / location, width, height, colour);
    auto* node = Make<ScraperSystemMedia>(*scrapedSystem, "System image " + std::to_string(static_cast<int>(type)));
    node->SetMediaType(type);
    node->SetSource(MediaSource::LaunchBox);
    node->SetStorageLocation(location);
    return file;
}

MixImage* TestMixFixture::AddMix(const std::string& name, int width, int height)
{
    auto* mix = Make<MixImage>(*m_mixData, name);
    TestValues::SetVector2(*mix, "CanvasPixelSize", static_cast<float>(width), static_cast<float>(height));
    return mix;
}

MixImageFallback* TestMixFixture::AddFallback(MixImage& mix, const std::string& name, int width, int height)
{
    auto* fallback = Make<MixImageFallback>(mix, name);
    TestValues::SetVector2(*fallback, "CanvasPixelSize", static_cast<float>(width), static_cast<float>(height));
    return fallback;
}

MixLayer* TestMixFixture::AddLayer(GDItem& parent, const std::string& name, const GDItem* media)
{
    auto* layer = Make<MixLayer>(parent, name);
    if (media != nullptr)
        TestValues::SetReference(*layer, "MediaConfig", *media);
    return layer;
}

ScraperGameMixConfig* TestMixFixture::AddMixConfig(const std::string& name, const std::string& outputTag, const MixImage* mix)
{
    auto* config = Make<ScraperGameMixConfig>(*gameConfig, name);
    config->SetOutputTag(outputTag);
    if (mix != nullptr)
        TestValues::SetReference(*config, "Mix", *mix);
    return config;
}

} // namespace RetroManagerTests
