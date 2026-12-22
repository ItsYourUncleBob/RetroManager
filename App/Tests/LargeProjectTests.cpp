// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "GDDescription.h"
#include "GDLoader.h"
#include "GDSerializer.h"
#include "Support/LargeProjectBuilder.h"
#include "Support/TestFolder.h"
#include "Systems/RetroSystemTable.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

// The generator behind the performance measurement (RetroManagerPerf) at a small size, so that it cannot rot.
TEST_CASE("The large project generator builds, saves and loads a small project")
{
    const auto table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());

    LargeProjectSize size;
    size.systems = 2;
    size.gamesPerSystem = 20;
    size.mediaPerGame = 3;
    auto built = LargeProjectBuilder::Build(size, *table);
    REQUIRE_MESSAGE(built.has_value(), (built ? "" : built.error().ToString()));
    CHECK(built->systemCount == 2);
    CHECK(built->gameCount == 40);
    CHECK(built->scraperGameCount == 40);
    CHECK(built->mediaCount == 120);
    REQUIRE(built->firstScraperGame != nullptr);
    CHECK(built->firstScraperGame->Game() == built->firstGame);
    CHECK(built->firstGame->Description().size() == 400);

    const TestFolder folder("LargeProject");
    built->document->SetPath(folder.Path() / "Large.gddata.json");
    REQUIRE(GDSerializer(GDDescription::Instance()).Save(*built->document).has_value());
    CHECK(std::filesystem::exists(folder.Path() / "Systems" / (table->Systems()[0].id + ".retrosystem.json")));
    CHECK(std::filesystem::exists(folder.Path() / "Scraped" / (table->Systems()[1].id + ".scrapersystem.json")));

    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    CHECK(loader.Problems().empty());
    CHECK(loaded.Objects().Count() == built->document->Objects().Count());

    auto* game = dynamic_cast<RetroGame*>(loaded.Find(built->firstGame->Id()));
    auto* scrapedGame = dynamic_cast<ScraperGame*>(loaded.Find(built->firstScraperGame->Id()));
    auto* media = dynamic_cast<ScraperGameMedia*>(loaded.Find(built->firstMedia->Id()));
    REQUIRE(game != nullptr);
    REQUIRE(scrapedGame != nullptr);
    REQUIRE(media != nullptr);
    CHECK(scrapedGame->Game() == game);
    CHECK(game->Description() == built->firstGame->Description());
    CHECK(media->ConfigRef() != nullptr);
    CHECK(media->StorageLocation() == built->firstMedia->StorageLocation());
}

TEST_CASE("The large project generator refuses sizes it cannot build")
{
    const auto table = RetroSystemTable::LoadText(
        R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [{"Id": "nes", "CacheId": 1, "Category": "Console"}]})");
    REQUIRE(table.has_value());
    LargeProjectSize size;
    size.systems = 2;
    CHECK_FALSE(LargeProjectBuilder::Build(size, *table).has_value());
    size.systems = 1;
    size.mediaPerGame = LargeProjectBuilder::MaxMediaPerGame + 1;
    CHECK_FALSE(LargeProjectBuilder::Build(size, *table).has_value());
}
