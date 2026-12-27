// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <map>

#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Scraper/Scrape/ScrapeCacheNames.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Scraper/Scrape/ScrapeSnapshotBuilder.h"
#include "Support/TestScrapeFixture.h"
#include "Support/TestValues.h"

using namespace RetroManager;
using namespace RetroManagerTests;

TEST_CASE("CacheName: the name the cache holds exactly wins")
{
    ScrapeCacheNames names;
    names.Add("snes", "Some Game (USA)", 3);
    names.Add("snes", "Some Game", 9);
    CHECK(names.Choose("snes", "Some Game (USA)", false) == "Some Game (USA)");
    CHECK(names.Choose("snes", "Some Game", false) == "Some Game");
}

TEST_CASE("CacheName: one cache name that is the same title once tags, case and punctuation are ignored")
{
    ScrapeCacheNames names;
    names.Add("snes", "Some Game", 4);
    names.Add("snes", "Other: Quest", 0);
    names.Add("nes", "Third Game", 2);
    CHECK(names.Choose("snes", "Some Game (USA) (Rev 1)", false) == "Some Game");
    CHECK(names.Choose("snes", "SOME GAME [!]", false) == "Some Game");
    CHECK(names.Choose("snes", "Other - Quest (Europe)", false) == "Other: Quest");
    // The same title on another system is not a match.
    CHECK(names.Choose("snes", "Third Game (USA)", false) == "Third Game (USA)");
    CHECK(names.Choose("nes", "Third Game (USA)", false) == "Third Game");
}

TEST_CASE("CacheName: several cache names match, each tie-break")
{
    SUBCASE("the name equal to the tag-stripped name, ignoring case, comes first")
    {
        ScrapeCacheNames names;
        names.Add("snes", "Some Game", 1);
        names.Add("snes", "some game!", 50);
        names.Add("snes", "Some Game (Japan)", 80);
        CHECK(names.Choose("snes", "Some Game (USA)", false) == "Some Game");
    }
    SUBCASE("then the name with the most media records")
    {
        ScrapeCacheNames names;
        names.Add("snes", "Some Game (Europe)", 2);
        names.Add("snes", "Some Game (Japan)", 7);
        names.Add("snes", "Some Game (Beta)", 5);
        CHECK(names.Choose("snes", "Some Game (USA)", false) == "Some Game (Japan)");
    }
    SUBCASE("then the first alphabetically")
    {
        ScrapeCacheNames names;
        names.Add("snes", "Some Game (Japan)", 3);
        names.Add("snes", "Some Game (Europe)", 3);
        CHECK(names.Choose("snes", "Some Game (USA)", false) == "Some Game (Europe)");
    }
    SUBCASE("equal ignoring case: the most records, then alphabetical")
    {
        ScrapeCacheNames names;
        names.Add("snes", "SOME GAME", 2);
        names.Add("snes", "Some Game", 2);
        CHECK(names.Choose("snes", "Some Game (USA)", false) == "SOME GAME");
    }
}

TEST_CASE("CacheName: no match, an empty key and arcade systems keep the game's own name")
{
    ScrapeCacheNames names;
    names.Add("snes", "Some Game", 4);
    names.Add("snes", "(Only Tags)", 1);
    names.Add("mame", "1942 (Revision B)", 3);
    names.Add("mame", "1942", 3);
    CHECK(names.Choose("snes", "Different Game (USA)", false) == "Different Game (USA)");
    // A name that is only a bracketed group, or only punctuation, has no key.
    CHECK(names.Choose("snes", "(Only Tags)", false) == "(Only Tags)");
    CHECK(names.Choose("snes", "(Other Tags)", false) == "(Other Tags)");
    CHECK(names.Choose("snes", "!!!", false) == "!!!");
    CHECK(names.Choose("snes", "", false).empty());
    CHECK(names.Choose("unknown", "Some Game (USA)", false) == "Some Game (USA)");
    // Arcade: exact only.
    CHECK(names.Choose("mame", "1942 (Revision B)", true) == "1942 (Revision B)");
    CHECK(names.Choose("mame", "1942 (Euro)", true) == "1942 (Euro)");
    CHECK(names.NameCount() == 4);
}

TEST_CASE("CacheName: the snapshot uses the cache's names; a CacheName that is already set is never changed")
{
    TestScrapeFixture fixture("CacheNamesSnapshot");
    RetroGame* usa = fixture.AddGame("Mystic Quest (USA)");
    fixture.AddGame("Mystic Quest (Europe)");
    RetroGame* fresh = fixture.AddGame("Brand New (USA)");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
    ScrapeCacheNames names;
    names.Add("snes", "Mystic Quest", 5);

    auto built = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::Scrape, &names);
    REQUIRE(built.has_value());
    std::map<std::string, const ScrapeGameWork*> byName;
    for (const ScrapeGameWork& game : built->systems[0].games)
        byName[game.name] = &game;
    // Two project games, one cache name (regional variants of one title).
    CHECK(byName["Mystic Quest (USA)"]->cacheName == "Mystic Quest");
    CHECK(byName["Mystic Quest (Europe)"]->cacheName == "Mystic Quest");
    CHECK(byName["Mystic Quest (USA)"]->cacheNameIsNew);
    CHECK(byName["Brand New (USA)"]->cacheName == "Brand New (USA)");

    // Without the names: the game's own name.
    auto plain = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table);
    REQUIRE(plain.has_value());
    CHECK(plain->systems[0].games[0].cacheName == plain->systems[0].games[0].name);

    // Once a ScraperGame has a CacheName it stays, whatever the cache holds now.
    ScrapeRunResult run;
    for (const ScrapeGameWork* work : {byName["Mystic Quest (USA)"], byName["Brand New (USA)"]})
    {
        ScrapeSlotResult slot;
        slot.outcome = ScrapeOutcome::Seeded;
        slot.systemId = "snes";
        slot.gameId = work->gameId;
        slot.gameName = work->name;
        slot.cacheName = work->cacheName;
        slot.cacheNameIsNew = true;
        slot.hasRecord = true;
        slot.slotName = "Box";
        slot.record.platform = 21;
        slot.record.gameName = CacheString(work->cacheName);
        slot.record.SetMediaType(GameImageMediaType::BoxFront);
        slot.record.storageLocation = CacheString(work->cacheName + "/BoxFront.png");
        run.slots.push_back(slot);
    }
    MediaCacheStore cache(fixture.cacheRoot);
    REQUIRE(cache.Load().has_value());
    REQUIRE(ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache).has_value());
    names.Add("snes", "Brand New", 9);
    auto again = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::Scrape, &names);
    REQUIRE(again.has_value());
    for (const ScrapeGameWork& game : again->systems[0].games)
    {
        if (game.name == "Brand New (USA)")
        {
            CHECK(game.cacheName == "Brand New (USA)");
            CHECK_FALSE(game.cacheNameIsNew);
        }
        if (game.name == "Mystic Quest (USA)")
            CHECK(game.cacheName == "Mystic Quest");
    }
    (void)usa;
    (void)fresh;
}

TEST_CASE("CacheName: two project games that share one cache name are applied as two ScraperGames")
{
    TestScrapeFixture fixture("CacheNamesShared");
    fixture.AddGame("Mystic Quest (USA)");
    fixture.AddGame("Mystic Quest (Europe)");
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
    fixture.UseLaunchBox();
    fixture.NoScreenScraper();
    fixture.RouteLaunchBoxImages();
    ScrapeCacheNames names;
    names.Add("snes", "Mystic Quest", 0);
    auto built = ScrapeSnapshotBuilder::Build(fixture.project.Document(), {}, fixture.table, ScrapeSnapshotBuilder::Purpose::Scrape, &names);
    REQUIRE(built.has_value());
    const ScrapeRunResult run = fixture.Run(*built, 1);
    // One download; the other game shares the record (same name, same type).
    CHECK(fixture.http.Total() == 1);
    CHECK(fixture.RecordsOnDisk() == 1);
    for (const ScrapeSlotResult& slot : run.slots)
        CHECK(slot.cacheName == "Mystic Quest");
    MediaCacheStore cache(fixture.cacheRoot);
    REQUIRE(cache.Load().has_value());
    const auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache);
    REQUIRE(applied.has_value());
    CHECK(applied->gamesCreated == 2);
    CHECK(applied->gameMediaCreated == 2);
    CHECK(applied->cacheNamesFixed == 2);
}
