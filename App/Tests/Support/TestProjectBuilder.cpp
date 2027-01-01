#include "Support/TestProjectBuilder.h"

#include <cstdint>
#include <string>
#include <utility>

#include <doctest/doctest.h>

#include "Data/Destinations/Destinations.h"
#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/MetaDataMapEntry.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroImageSource.h"
#include "Data/Games/RetroSystems.h"
#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/ImageTransform.h"
#include "Data/Mix/MixData.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/Mix/ScraperStaticImageConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Data/Scraper/ScraperSystemMediaConfig.h"
#include "Data/Scraper/ScraperSystemMediaFallback.h"
#include "Data/Scraper/StaticFileFallback.h"
#include "GDDescription.h"
#include "GDRegistry.h"
#include "GDSerializer.h"
#include "Support/TestNewProject.h"
#include "Support/TestValues.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

namespace
{

// Makes a new item of class T, names it and adds it under `parent`.
template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

// The first child of class T (the fixed containers).
template <class T>
T* Find(GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    FAIL("no child of the wanted class under " << parent.Name());
    return nullptr;
}

} // namespace

TestProjectBuilder::TestProjectBuilder(TestProjectMode mode)
{
    const bool everything = mode == TestProjectMode::EveryProperty;
    m_document = std::make_unique<GDDocument>("Small");
    std::unique_ptr<RetroProject> project = TestNewProject::Create(*m_document);
    Parts& p = m_parts;
    p.project = project.get();
    project->SetName("Small");
    if (!everything)
    {
        TestValues::SetText(*project, "ProjectName", "Small test project");
        TestValues::SetText(*project, "ScrapeCacheRoot", "D:/Example/ScrapeCache");
    }

    GamesData* games = Find<GamesData>(*project);
    ScraperData* scraper = Find<ScraperData>(*project);
    Destinations* destinations = Find<Destinations>(*project);
    GamesConfig* gamesConfig = Find<GamesConfig>(*games);
    RetroSystems* systems = Find<RetroSystems>(*games);
    ScraperConfig* scraperConfig = Find<ScraperConfig>(*scraper);
    ScrapedData* scraped = Find<ScrapedData>(*scraper);
    MixData* mixData = Find<MixData>(*scraper);
    MixMediaSources* mixSources = Find<MixMediaSources>(*mixData);

    // --- Games ---
    auto* imageSource = Make<RetroImageSource>(*gamesConfig, "Device Image");
    auto* folderSource = Make<RetroFolderSource>(*gamesConfig, "Share Folder");
    Make<MetaDataMapEntry>(*imageSource, "fanart");
    auto* mapEntry = Make<MetaDataMapEntry>(*folderSource, "controlpanel");
    p.snes = Make<RetroSystem>(*systems, "snes");
    p.nes = Make<RetroSystem>(*systems, "nes");
    p.quest = Make<RetroGame>(*p.snes, "Example Quest");
    p.racer = Make<RetroGame>(*p.snes, "Sample Racer");
    p.puzzle = Make<RetroGame>(*p.nes, "Demo Puzzle");

    // --- Mixes ---
    p.mix = Make<MixImage>(*mixData, "Marquee Mix");
    Make<ScraperStaticImageConfig>(*mixData, "Frame");
    auto* mixGameSource = Make<MixGameMediaSource>(*mixSources, "Clear Logo Source");
    mixGameSource->SetMediaType(GameImageMediaType::ClearLogo);
    Make<ScraperGameMediaFallback>(*mixGameSource, "Wheel Fallback")->SetMediaType(GameImageMediaType::WheelCarbon);
    Make<MixSystemMediaSource>(*mixSources, "System Logo Source");
    p.logoLayer = Make<MixLayer>(*p.mix, "Logo");
    p.backgroundLayer = Make<MixLayer>(*p.mix, "Background");
    Make<ImageClip>(*p.logoLayer, "Clip");
    Make<ImageResize>(*p.logoLayer, "Resize");
    Make<ImageTransform>(*p.logoLayer, "Transform");
    Make<MixLayer>(*p.logoLayer, "Shadow");
    auto* fallbackMix = Make<MixImageFallback>(*p.mix, "No Marquee");
    Make<MixLayer>(*fallbackMix, "Colour");

    // --- Scraper configuration ---
    auto* systemConfig = Make<ScraperSystemConfig>(*scraperConfig, "All Systems");
    auto* gameConfig = Make<ScraperGameConfig>(*systemConfig, "Games");
    p.boxSlot = Make<ScraperGameMediaConfig>(*gameConfig, "Box Front");
    Make<ScraperGameMediaFallback>(*p.boxSlot, "Box Back Fallback")->SetMediaType(GameImageMediaType::BoxBack);
    Make<ScraperSystemMediaFallback>(*p.boxSlot, "System Logo Fallback");
    Make<StaticFileFallback>(*p.boxSlot, "Placeholder");
    auto* mixSlot = Make<ScraperGameMixConfig>(*gameConfig, "Marquee");
    auto* systemSlot = Make<ScraperSystemMediaConfig>(*systemConfig, "System Logo");
    Make<ScraperSystemMediaFallback>(*systemSlot, "Wheel Fallback")->SetMediaType(SystemImageMediaType::SystemWheel);
    Make<StaticFileFallback>(*systemSlot, "Placeholder");

    // --- Scraped data ---
    p.scrapedSnes = Make<ScraperSystem>(*scraped, "snes");
    p.scrapedNes = Make<ScraperSystem>(*scraped, "nes");
    p.scrapedQuest = Make<ScraperGame>(*p.scrapedSnes, "Example Quest");
    auto* scrapedRacer = Make<ScraperGame>(*p.scrapedSnes, "Sample Racer");
    auto* scrapedPuzzle = Make<ScraperGame>(*p.scrapedNes, "Demo Puzzle");
    auto* questMedia = Make<ScraperGameMedia>(*p.scrapedQuest, "Box Front");
    Make<ScraperSystemMedia>(*p.scrapedSnes, "System Logo");

    // --- Destinations ---
    p.cabinet = Make<Destination>(*destinations, "Arcade cabinet");
    auto* staging = Make<Destination>(*destinations, "Staging folder");

    // --- Values ---
    if (everything)
    {
        for (GDObject* object : project->Subtree())
            TestValues::FillAll(*object);
    }
    if (!everything)
    {
        TestValues::SetBool(*imageSource, "UseForRoms", true);
        TestValues::SetText(*imageSource, "Filename", "D:/Example/device.img");
        TestValues::SetBool(*folderSource, "UseForMetaData", true);
        TestValues::SetBool(*folderSource, "UseForBios", true);
        TestValues::SetText(*folderSource, "FolderPath", "D:/Example/share");
        TestValues::SetStrings(*gamesConfig, "DatPaths", {"D:/Example/dats", "D:/Example/dats/example.dat"});
        TestValues::SetText(*gamesConfig, "LibretroDatabasePath", "D:/Example/libretro-database");
        TestValues::SetText(*gamesConfig, "MameListXmlPath", "D:/Example/mame.xml");
        TestValues::SetText(*gamesConfig, "FbneoListPath", "D:/Example/fbneo.dat");
        TestValues::SetText(*folderSource, "MediaSearchPattern", "media/{Tag}/{GameName}.*");
        TestValues::SetEnum(*folderSource, "MetaDataMode", "Exclude");
        TestValues::SetText(*mapEntry, "SrcTag", "controlpanel");
        TestValues::SetText(*mapEntry, "DstTag", "panel");
        TestValues::SetText(*p.snes, "System", "snes");
        TestValues::SetBool(*p.snes, "IsIncluded", true);
        TestValues::SetText(*p.nes, "System", "nes");
        TestValues::SetBool(*p.nes, "IsIncluded", true);
        TestValues::SetInt(*p.nes, "MaxGamesToKeep", 50);
        TestValues::SetBool(*p.quest, "IsIncluded", true);
        TestValues::SetBool(*p.quest, "MakeFavorite", true);
        TestValues::SetText(*p.quest, "RomPath", "./example-quest.zip");
        TestValues::SetText(*p.quest, "IdentifiedName", "Example Quest (USA)");
        TestValues::SetText(*p.quest, "IdentifiedBy", "Example DAT");
        TestValues::SetEnum(*p.quest, "DumpStatus", "Known");
        TestValues::SetEnum(*p.racer, "DumpStatus", "Unknown");
        TestValues::SetText(*p.quest, "Description", "A made-up adventure.\nIt exists only in tests.");
        TestValues::SetFloat(*p.quest, "Rating", 0.75f);
        TestValues::SetText(*p.quest, "Developer", "Example Studio");
        TestValues::SetText(*p.quest, "Genre", "Adventure");
        TestValues::SetText(*p.quest, "ImagePath", "./media/images/example-quest.png");
        TestValues::SetDictionary(*p.quest, "MetadataOrigins", {{"Description", "User"}, {"Developer", "Scraped"}});
        TestValues::SetDictionary(*p.quest, "CustomMediaPaths", {{"controlpanel", "./media/controlpanel/example-quest.png"}});
        // Not included: the sample shows an excluded game next to included ones.
        TestValues::SetBool(*p.racer, "IsIncluded", false);
        TestValues::SetText(*p.racer, "RomPath", "./sample-racer.zip");
        TestValues::SetBool(*p.puzzle, "IsIncluded", true);
        TestValues::SetText(*p.puzzle, "RomPath", "./demo-puzzle.zip");
        TestValues::SetBool(*p.puzzle, "MakeKidGame", true);
        TestValues::SetStrings(*systemConfig, "SpecificSystems", {"snes", "nes"});
        TestValues::SetEnums(*scraperConfig, "RegionPriority", {"NorthAmerica", "Europe", "World"});
        TestValues::SetText(*scraperConfig, "PixelcadeMarqueesPath", "D:/Example/Pixelcade");
        TestValues::SetEnum(*p.boxSlot, "MediaType", "BoxFront");
        TestValues::SetText(*p.boxSlot, "OutputTag", "image");
        TestValues::SetEnum(*p.boxSlot, "Source", "ScreenScraperFirst");
        TestValues::SetVector2(*p.boxSlot, "PreferredDimensions", 600.0f, 0.0f);
        TestValues::SetText(*mixSlot, "OutputTag", "marquee");
        TestValues::SetEnum(*systemSlot, "MediaType", "SystemLogo");
        TestValues::SetText(*p.scrapedQuest, "ScreenScraperGameId", "100001");
        TestValues::SetText(*p.scrapedQuest, "CacheName", "Example Quest");
        TestValues::SetText(*scrapedRacer, "CacheName", "Sample Racer");
        TestValues::SetText(*scrapedPuzzle, "CacheName", "Demo Puzzle");
        TestValues::SetText(*questMedia, "StorageLocation", "Example Quest/BoxFront.png");
        TestValues::SetEnum(*questMedia, "Source", "ScreenScraper");
        TestValues::SetVector2(*p.mix, "CanvasPixelSize", 1920.0f, 360.0f);
        TestValues::SetEnum(*p.backgroundLayer, "Kind", "SolidColor");
        TestValues::SetColor(*p.backgroundLayer, "FillColor", 20, 20, 60);
        TestValues::SetVector2(*p.logoLayer->Transform(), "Anchor", 0.5f, 0.5f);
        TestValues::SetVector2(*p.logoLayer->Transform(), "Origin", 0.5f, 0.5f);
        TestValues::SetFloat(*p.logoLayer->Display(), "ZIndex", 1.0f);
        TestValues::SetEnum(*p.cabinet, "Kind", "Batocera");
        TestValues::SetText(*p.cabinet, "RootPath", "D:/Example/share");
        TestValues::SetEnum(*staging, "Kind", "LocalFolder");
        TestValues::SetText(*staging, "RootPath", "D:/Example/staging");
        TestValues::SetBool(*staging, "ExportBios", false);
    }

    // Deterministic ids (the same mode writes the same files), then the references by those ids.
    std::uint64_t next = 0x0001000000000001;
    for (GDObject* object : project->Subtree())
        object->SetId(UniqueId(next++));

    TestValues::SetReference(*p.scrapedSnes, "System", *p.snes);
    TestValues::SetReference(*p.scrapedNes, "System", *p.nes);
    TestValues::SetReference(*p.scrapedQuest, "Game", *p.quest);
    TestValues::SetReference(*scrapedRacer, "Game", *p.racer);
    TestValues::SetReference(*scrapedPuzzle, "Game", *p.puzzle);
    TestValues::SetReference(*questMedia, "ConfigRef", *p.boxSlot);
    TestValues::SetReference(*mixSlot, "Mix", *p.mix);
    TestValues::SetReference(*p.logoLayer, "MediaConfig", *mixGameSource);
    for (RetroGame* game : {p.quest, p.racer, p.puzzle})
    {
        TestValues::SetReference(*game, "SourceForRom", *folderSource);
        TestValues::SetReference(*game, "SourceForImagePath", *imageSource);
    }
    if (everything)
    {
        for (const char* name : {"SourceForThumbnailPath", "SourceForMarqueePath", "SourceForFanartPath", "SourceForBoxbackPath", "SourceForBezelPath",
                                 "SourceForMapPath", "SourceForMixPath", "SourceForTitleshotPath", "SourceForWheelPath", "SourceForMagazinePath",
                                 "SourceForCartridgePath", "SourceForBoxartPath", "SourceForVideoPath", "SourceForManualPath"})
            TestValues::SetReference(*p.quest, name, *folderSource);
    }

    REQUIRE(m_document->SetRoot(std::move(project)).has_value());
}

void TestProjectBuilder::Save(const std::filesystem::path& folder, const std::string& name)
{
    std::filesystem::create_directories(folder);
    m_document->SetPath(folder / (name + ".rmproj"));
    const std::expected<void, Error> saved = GDSerializer(GDDescription::Instance()).Save(*m_document);
    if (!saved)
        FAIL("save failed: " << saved.error().ToString());
}

} // namespace RetroManagerTests
