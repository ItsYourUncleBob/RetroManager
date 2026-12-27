// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Data/Mix/MixData.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDRegistry.h"
#include "Support/TestScrapeFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

template <class T>
T* Make(GDItem& parent, const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    T* raw = created.get();
    REQUIRE(parent.AddChild(std::move(created)).has_value());
    return raw;
}

template <class T>
T* Find(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    FAIL("a child is missing");
    return nullptr;
}

ScraperData* ScraperOf(TestScrapeFixture& fixture)
{
    return Find<ScraperData>(*fixture.project.Document().Root());
}

// The scraped node of a game, with a media node for a slot.
ScraperGameMedia* AddScraped(TestScrapeFixture& fixture, RetroSystem& system, RetroGame& game, const std::string& cacheName, GameMediaSourceConfig& slot,
                             const std::string& location, bool locked)
{
    ScrapedData* scraped = Find<ScrapedData>(*ScraperOf(fixture));
    ScraperSystem* scrapedSystem = nullptr;
    for (const auto& child : scraped->Children())
        if (auto* candidate = dynamic_cast<ScraperSystem*>(child.get()); candidate != nullptr && candidate->SystemRef().id == system.Id())
            scrapedSystem = candidate;
    if (scrapedSystem == nullptr)
    {
        scrapedSystem = Make<ScraperSystem>(*scraped, system.Name());
        TestValues::SetReference(*scrapedSystem, "System", system);
    }
    ScraperGame* scrapedGame = nullptr;
    for (const auto& child : scrapedSystem->Children())
        if (auto* candidate = dynamic_cast<ScraperGame*>(child.get()); candidate != nullptr && candidate->GameRef().id == game.Id())
            scrapedGame = candidate;
    if (scrapedGame == nullptr)
    {
        scrapedGame = Make<ScraperGame>(*scrapedSystem, game.Name());
        TestValues::SetReference(*scrapedGame, "Game", game);
        TestValues::SetText(*scrapedGame, "CacheName", cacheName);
    }
    auto* media = Make<ScraperGameMedia>(*scrapedGame, "BoxFront");
    TestValues::SetReference(*media, "ConfigRef", slot);
    TestValues::SetText(*media, "StorageLocation", location);
    TestValues::SetBool(*media, "Locked", locked);
    return media;
}

} // namespace

TEST_CASE("Snapshot: Project and System scopes take only the games that are included; an explicit list takes exactly those")
{
    TestScrapeFixture fixture("SnapIncluded");
    RetroGame* in = fixture.AddGame("Included Game");
    RetroGame* out = fixture.AddGame("Excluded Game", nullptr, false);
    fixture.AddGame("Nes Game", fixture.nes);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);

    const ScrapeSnapshot project = fixture.Snapshot();
    CHECK(project.GameCount() == 2);
    CHECK(project.SlotCount() == 2);
    CHECK(project.gamesInScope == 2);

    ScrapeScopeRequest system;
    system.scope = ScrapeScope::System;
    system.systemId = "snes";
    const ScrapeSnapshot snes = fixture.Snapshot(system);
    REQUIRE(snes.systems.size() == 1);
    REQUIRE(snes.systems[0].games.size() == 1);
    CHECK(snes.systems[0].games[0].name == "Included Game");
    CHECK(snes.systems[0].systemId == "snes");
    CHECK(snes.systems[0].platform == 21);
    CHECK(snes.systems[0].screenScraperId == 4);
    CHECK(snes.systems[0].launchBoxNames == std::vector<std::string>{"Test Console"});

    ScrapeScopeRequest list;
    list.scope = ScrapeScope::Games;
    list.gameIds = {out->Id(), in->Id()};
    const ScrapeSnapshot games = fixture.Snapshot(list);
    REQUIRE(games.systems.size() == 1);
    CHECK(games.systems[0].games.size() == 2);

    ScrapeScopeRequest missing;
    missing.scope = ScrapeScope::Games;
    missing.gameIds = {UniqueId(0x7777)};
    CHECK_FALSE(ScrapeSnapshotBuilder::Build(fixture.project.Document(), missing, fixture.table).has_value());
    missing.scope = ScrapeScope::System;
    missing.systemId = "no-such-system";
    CHECK_FALSE(ScrapeSnapshotBuilder::Build(fixture.project.Document(), missing, fixture.table).has_value());

    // A game of an excluded system is not effectively included.
    fixture.snes->SetIsIncluded(false);
    const ScrapeSnapshot withoutSnes = fixture.Snapshot();
    CHECK(withoutSnes.GameCount() == 1);
}

TEST_CASE("Snapshot: which configurations apply to a system")
{
    TestScrapeFixture fixture("SnapConfigs");
    fixture.AddGame("Snes Game");
    fixture.AddGame("Nes Game", fixture.nes);
    fixture.AddSlot("Everywhere", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    auto* nesConfig = Make<ScraperSystemConfig>(*fixture.config, "Nes Only");
    nesConfig->SpecificSystemsMutable() = {"nes"};
    auto* nesGames = Make<ScraperGameConfig>(*nesConfig, "Games");
    auto* nesSlot = Make<ScraperGameMediaConfig>(*nesGames, "Nes Slot");
    nesSlot->SetMediaType(GameImageMediaType::Screenshot);

    const ScrapeSnapshot snapshot = fixture.Snapshot();
    REQUIRE(snapshot.systems.size() == 2);
    for (const ScrapeSystemWork& system : snapshot.systems)
    {
        REQUIRE(system.games.size() == 1);
        if (system.systemId == "snes")
        {
            REQUIRE(system.games[0].slots.size() == 1);
            CHECK(system.games[0].slots[0].slotName == "Everywhere");
        }
        else
        {
            REQUIRE(system.games[0].slots.size() == 2);
            CHECK(system.games[0].slots[0].slotName == "Everywhere");
            CHECK(system.games[0].slots[1].slotName == "Nes Slot");
        }
    }
}

TEST_CASE("Snapshot: a slot is its own chain of candidates, with the source and region it asks for")
{
    TestScrapeFixture fixture("SnapChain");
    fixture.AddGame("Chain Game");
    fixture.SetRegionPriority({RegionEnum::Europe, RegionEnum::World});
    fixture.config->SetDefaultSource(ImageSource::ScreenScraperFirst);
    auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::Any);
    slot->SetPreferredDimensions(Vector2{600.0f, 0.0f});
    slot->SetDimensionTolerance(2.0);
    slot->SetDimensionMatchMode(DimensionMatch::PreferSmallest);
    auto* second = fixture.AddGameFallback(*slot, "Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxOnly);
    second->SetRegionOverride(RegionEnum::Japan);
    fixture.AddSystemFallback(*slot, "System", SystemImageMediaType::SystemLogo, ImageSource::ScreenScraperOnly);
    fixture.AddStaticFallback(*slot, "File", "Art/Placeholder.png");

    const ScrapeSnapshot snapshot = fixture.Snapshot();
    REQUIRE(snapshot.systems.size() == 1);
    const ScrapeSlot& built = snapshot.systems[0].games[0].slots[0];
    REQUIRE(built.chain.size() == 4);
    CHECK(built.slotId == slot->Id());
    CHECK(built.chain[0].kind == ScrapeCandidate::Kind::GameMedia);
    CHECK(built.chain[0].gameType == GameImageMediaType::BoxFront);
    // Any is the project's default source.
    CHECK(built.chain[0].source == ImageSource::ScreenScraperFirst);
    CHECK(built.chain[0].regionPriority == std::vector<RegionEnum>{RegionEnum::Europe, RegionEnum::World});
    CHECK(built.chain[0].preferredWidth == 600);
    CHECK(built.chain[0].preferredHeight == 0);
    CHECK(built.chain[0].dimensionTolerance == 2.0);
    CHECK(built.chain[0].dimensionMatch == DimensionMatch::PreferSmallest);
    CHECK(built.chain[0].HasDimensionSearch());
    CHECK(built.chain[1].gameType == GameImageMediaType::ClearLogo);
    CHECK(built.chain[1].source == ImageSource::LaunchBoxOnly);
    CHECK(built.chain[1].regionPriority == std::vector<RegionEnum>{RegionEnum::Japan});
    CHECK_FALSE(built.chain[1].HasDimensionSearch());
    CHECK(built.chain[2].kind == ScrapeCandidate::Kind::SystemMedia);
    CHECK(built.chain[2].systemType == SystemImageMediaType::SystemLogo);
    CHECK(built.chain[3].kind == ScrapeCandidate::Kind::StaticFile);
    // A relative file is relative to the project folder.
    CHECK(built.chain[3].staticFile == fixture.project.Root() / "Art" / "Placeholder.png");

    SUBCASE("without a default source Any is LaunchBoxFirst")
    {
        fixture.config->SetDefaultSource(ImageSource::Any);
        const ScrapeSnapshot again = fixture.Snapshot();
        CHECK(again.systems[0].games[0].slots[0].chain[0].source == ImageSource::LaunchBoxFirst);
    }
}

TEST_CASE("Snapshot: the facts about a game the sources need")
{
    TestScrapeFixture fixture("SnapGame");
    RetroGame* game = fixture.AddGame("Fact Game");
    game->SetRomPath("./Roms/Fact Game.sfc");
    game->SetCrc32("0A0B0C0D");
    game->SetMd5("0123456789abcdef0123456789abcdef");
    game->SetSha1("0123456789abcdef0123456789abcdef01234567");
    game->SetScreenScraperId(4242);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fs::create_directories(fixture.project.Root() / "roms" / "snes" / "Roms");
    {
        std::ofstream rom(fixture.project.Root() / "roms" / "snes" / "Roms" / "Fact Game.sfc", std::ios::binary);
        rom << std::string(1234, 'x');
    }
    ScrapeScopeRequest request;
    request.romFolder = fixture.project.Root() / "roms";
    const ScrapeSnapshot snapshot = fixture.Snapshot(request);
    const ScrapeGameWork& work = snapshot.systems[0].games[0];
    CHECK(work.name == "Fact Game");
    CHECK(work.cacheName == "Fact Game");
    CHECK(work.cacheNameIsNew);
    CHECK(work.romFileName == "Fact Game.sfc");
    CHECK(work.romPath == "./Roms/Fact Game.sfc");
    CHECK(work.romSize == 1234);
    CHECK(work.crc32 == "0A0B0C0D");
    CHECK(work.md5 == "0123456789abcdef0123456789abcdef");
    CHECK(work.sha1 == "0123456789abcdef0123456789abcdef01234567");
    CHECK(work.screenScraperGameId == "4242");
    CHECK(snapshot.cacheRoot == (fixture.project.Root() / "cache").lexically_normal());
}

TEST_CASE("Snapshot: slots that are satisfied or locked are left out, a node whose file is gone counts as missing")
{
    TestScrapeFixture fixture("SnapSatisfied");
    RetroGame* satisfied = fixture.AddGame("Satisfied");
    RetroGame* locked = fixture.AddGame("Locked");
    RetroGame* stale = fixture.AddGame("Stale");
    RetroGame* renamed = fixture.AddGame("Renamed Now");
    RetroGame* plain = fixture.AddGame("Plain");
    auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    (void)plain;

    fs::create_directories(fixture.cacheRoot / "snes" / "Satisfied");
    {
        std::ofstream file(fixture.cacheRoot / "snes" / "Satisfied" / "BoxFront.png", std::ios::binary);
        file << "x";
    }
    AddScraped(fixture, *fixture.snes, *satisfied, "Satisfied", *slot, "Satisfied/BoxFront.png", false);
    AddScraped(fixture, *fixture.snes, *locked, "Locked", *slot, "Locked/BoxFront.png", true);
    ScraperGameMedia* staleNode = AddScraped(fixture, *fixture.snes, *stale, "Stale", *slot, "Stale/BoxFront.png", false);
    AddScraped(fixture, *fixture.snes, *renamed, "Original Name", *slot, "Original Name/BoxFront.png", false);

    const ScrapeSnapshot snapshot = fixture.Snapshot();
    CHECK(snapshot.slotsInScope == 5);
    CHECK(snapshot.slotsSatisfied == 1);
    CHECK(snapshot.slotsLocked == 1);
    CHECK(snapshot.slotsStale == 2);
    REQUIRE(snapshot.systems.size() == 1);
    std::map<std::string, const ScrapeGameWork*> byName;
    for (const ScrapeGameWork& game : snapshot.systems[0].games)
        byName[game.name] = &game;
    CHECK(byName.size() == 3);
    CHECK_FALSE(byName.contains("Satisfied"));
    CHECK_FALSE(byName.contains("Locked"));
    REQUIRE(byName.contains("Stale"));
    CHECK(byName["Stale"]->slots[0].staleNodeId == staleNode->Id());
    // The cache name is fixed at the first scrape: a game renamed since keeps its old one.
    REQUIRE(byName.contains("Renamed Now"));
    CHECK(byName["Renamed Now"]->cacheName == "Original Name");
    CHECK_FALSE(byName["Renamed Now"]->cacheNameIsNew);
    CHECK(byName["Plain"]->cacheNameIsNew);
    CHECK(byName["Plain"]->slots[0].staleNodeId.IsNull());
}

TEST_CASE("Snapshot: a reference to a missing file outside the cache is left alone and noted")
{
    TestScrapeFixture fixture("SnapAbsolute");
    RetroGame* game = fixture.AddGame("Referenced");
    auto* slot = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    AddScraped(fixture, *fixture.snes, *game, "Referenced", *slot, "D:/Example/gone/BoxFront.png", false);
    const ScrapeSnapshot snapshot = fixture.Snapshot();
    CHECK(snapshot.SlotCount() == 0);
    REQUIRE_FALSE(snapshot.notes.empty());
    CHECK(snapshot.notes[0].find("D:/Example/gone/BoxFront.png") != std::string::npos);
}

TEST_CASE("Snapshot: the slots of mixes come from the layers' media sources; a system's own images are one per type")
{
    TestScrapeFixture fixture("SnapMix");
    fixture.AddGame("Mix Game");
    ScraperData* scraper = ScraperOf(fixture);
    auto* mixData = Find<MixData>(*scraper);
    auto* sources = Find<MixMediaSources>(*mixData);
    auto* logoSource = Make<MixGameMediaSource>(*sources, "Logo Source");
    logoSource->SetMediaType(GameImageMediaType::ClearLogo);
    auto* systemSource = Make<MixSystemMediaSource>(*sources, "System Source");
    systemSource->SetMediaType(SystemImageMediaType::SystemWheel);
    auto* mix = Make<MixImage>(*mixData, "Marquee");
    auto* layer = Make<MixLayer>(*mix, "Logo Layer");
    TestValues::SetReference(*layer, "MediaConfig", *logoSource);
    auto* inner = Make<MixLayer>(*layer, "Inner");
    TestValues::SetReference(*inner, "MediaConfig", *systemSource);
    auto* mixConfig = Make<ScraperGameMixConfig>(*fixture.gameConfig, "Marquee Mix");
    TestValues::SetReference(*mixConfig, "Mix", *mix);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    fixture.AddSystemSlot("Wheel", SystemImageMediaType::SystemWheel, ImageSource::ScreenScraperOnly);

    const ScrapeSnapshot snapshot = fixture.Snapshot();
    REQUIRE(snapshot.systems.size() == 1);
    std::vector<std::string> names;
    for (const ScrapeSlot& slot : snapshot.systems[0].games[0].slots)
        names.push_back(slot.slotName);
    CHECK(names == std::vector<std::string>{"Box", "Logo Source"});
    // One image per system media type: the slot of the configuration and the mix source of the same type are one.
    REQUIRE(snapshot.systems[0].systemSlots.size() == 1);
    CHECK(snapshot.systems[0].systemSlots[0].slotName == "Wheel");
    CHECK(snapshot.systems[0].systemSlots[0].isSystemSlot);
}
