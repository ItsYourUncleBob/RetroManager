// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "Systems/RetroSystemLabels.h"
#include "Systems/RetroSystemTableService.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr const char* TwoSystems = R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
  {"Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Manufacturer": "Nintendo", "Category": "Console", "ScreenScraperId": 4},
  {"Id": "gba", "CacheId": 23, "DisplayName": "Game Boy Advance", "Manufacturer": "Nintendo", "Category": "Handheld", "ScreenScraperId": 12},
  {"Id": "c64", "CacheId": 5, "DisplayName": "commodore 64", "Manufacturer": "Commodore", "Category": "Computer", "ScreenScraperId": 66}
]})";

// Leaves the service empty whatever a test did.
struct ServiceScope
{
    ServiceScope() { RetroSystemTableService::Clear(); }
    ~ServiceScope() { RetroSystemTableService::Clear(); }
};

} // namespace

TEST_CASE("The service loads the shipped table from the application asset folder")
{
    const ServiceScope scope;
    CHECK_FALSE(RetroSystemTableService::HasTable());
    const auto loaded = RetroSystemTableService::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data");
    REQUIRE(loaded.has_value());
    CHECK(RetroSystemTableService::HasTable());
    CHECK(RetroSystemTableService::Table().Find("snes") != nullptr);
}

TEST_CASE("A table that cannot be loaded leaves the service empty and returns the error")
{
    const ServiceScope scope;
    const TestFolder folder("ServiceMissing");

    CHECK_FALSE(RetroSystemTableService::Load(folder.Path()).has_value()); // no Systems.json there
    CHECK_FALSE(RetroSystemTableService::HasTable());

    {
        std::ofstream(folder.Path() / RetroSystemTableService::FileName, std::ios::binary) << "{ not json";
    }
    CHECK_FALSE(RetroSystemTableService::Load(folder.Path()).has_value());
    CHECK(RetroSystemTableService::Table().Systems().empty());

    // A good table that was loaded is dropped by a later failed load.
    REQUIRE(RetroSystemTableService::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data").has_value());
    CHECK_FALSE(RetroSystemTableService::Load(folder.Path()).has_value());
    CHECK_FALSE(RetroSystemTableService::HasTable());
}

TEST_CASE("Labels show the display name and id, mark unknown ids and sort by name or category")
{
    const auto table = RetroSystemTable::LoadText(TwoSystems);
    REQUIRE(table.has_value());

    CHECK(RetroSystemLabels::Label(*table, "snes") == "Super Nintendo (snes)");
    CHECK(RetroSystemLabels::Label(*table, "zx81") == "zx81 (unknown system)");
    CHECK(RetroSystemLabels::Label(*table, "") == "(none)");
    CHECK(RetroSystemLabels::Label(*table->Find("gba")) == "Game Boy Advance (gba)");

    // By display name without regard to case: commodore 64, Game Boy Advance, Super Nintendo.
    const auto byName = RetroSystemLabels::SortedByName(*table);
    REQUIRE(byName.size() == 3);
    CHECK(byName[0]->id == "c64");
    CHECK(byName[1]->id == "gba");
    CHECK(byName[2]->id == "snes");

    // By category: Console, Handheld, Computer.
    const auto byCategory = RetroSystemLabels::SortedByCategory(*table);
    REQUIRE(byCategory.size() == 3);
    CHECK(byCategory[0]->id == "snes");
    CHECK(byCategory[1]->id == "gba");
    CHECK(byCategory[2]->id == "c64");
}

TEST_CASE("The search matches every word in the name, id or manufacturer")
{
    const auto table = RetroSystemTable::LoadText(TwoSystems);
    REQUIRE(table.has_value());
    const RetroSystemInfo& snes = *table->Find("snes");
    CHECK(RetroSystemLabels::Matches(snes, ""));
    CHECK(RetroSystemLabels::Matches(snes, "super"));
    CHECK(RetroSystemLabels::Matches(snes, "SNES"));
    CHECK(RetroSystemLabels::Matches(snes, "nintendo super"));
    CHECK_FALSE(RetroSystemLabels::Matches(snes, "nintendo sega"));
    CHECK_FALSE(RetroSystemLabels::Matches(snes, "atari"));
}
