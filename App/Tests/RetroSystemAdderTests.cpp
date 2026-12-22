// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Data/RetroProject.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDItem.h"
#include "Support/TestNewProject.h"
#include "Systems/RetroSystemAdder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr const char* FourSystems = R"({"$format": "RetroManager.Systems", "$formatVersion": 1, "Systems": [
  {"Id": "snes", "CacheId": 21, "DisplayName": "Super Nintendo", "Manufacturer": "Nintendo", "Category": "Console", "ScreenScraperId": 4},
  {"Id": "nes", "CacheId": 17, "DisplayName": "Nintendo NES", "Manufacturer": "Nintendo", "Category": "Console", "ScreenScraperId": 3},
  {"Id": "gba", "CacheId": 23, "DisplayName": "Game Boy Advance", "Manufacturer": "Nintendo", "Category": "Handheld", "ScreenScraperId": 12},
  {"Id": "c64", "CacheId": 5, "DisplayName": "Commodore 64", "Manufacturer": "Commodore", "Category": "Computer", "ScreenScraperId": 66}
]})";

struct AdderFixture
{
    RetroSystemTable table = *RetroSystemTable::LoadText(FourSystems);
    GDDocument document{"Adder"};
    GDCommandStack stack;
    GDItem* container = nullptr;

    AdderFixture()
    {
        REQUIRE(document.SetRoot(TestNewProject::Create(document)).has_value());
        container = RetroSystemAdder::FindContainer(document);
        REQUIRE(container != nullptr);
    }

    std::vector<std::string> Ids() const
    {
        std::vector<std::string> ids;
        for (const auto& child : container->Children())
            ids.push_back(child->Name());
        return ids;
    }
};

std::vector<std::string> IdsOf(const std::vector<const RetroSystemInfo*>& systems)
{
    std::vector<std::string> ids;
    for (const RetroSystemInfo* info : systems)
        ids.push_back(info->id);
    return ids;
}

} // namespace

TEST_CASE("All table systems are missing from a new project, sorted by category then name")
{
    AdderFixture f;
    CHECK(f.container->Class().Name() == "RetroSystems");
    CHECK(IdsOf(RetroSystemAdder::MissingSystems(f.table, *f.container)) == std::vector<std::string>{"nes", "snes", "gba", "c64"});
}

TEST_CASE("Adding systems creates one RetroSystem each as ONE undo step")
{
    AdderFixture f;
    const auto added = RetroSystemAdder::Add(f.stack, *f.container, f.table, {"snes", "gba"});
    REQUIRE(added.has_value());
    CHECK(*added == 2);
    CHECK(f.Ids() == std::vector<std::string>{"snes", "gba"});
    CHECK(f.stack.Count() == 1);

    for (const auto& child : f.container->Children())
    {
        CHECK(child->Class().Name() == "RetroSystem");
        CHECK(child->GetProperty("System")->As<std::string>() == child->Name());
        CHECK(child->GetProperty("IsIncluded")->As<bool>());
    }
    // What is in the project is no longer offered.
    CHECK(IdsOf(RetroSystemAdder::MissingSystems(f.table, *f.container)) == std::vector<std::string>{"nes", "c64"});

    f.stack.Undo();
    CHECK(f.container->Children().empty());
    f.stack.Redo();
    CHECK(f.Ids() == std::vector<std::string>{"snes", "gba"});
}

TEST_CASE("An unknown id changes nothing; ids the project has and repeated ids are skipped")
{
    AdderFixture f;
    CHECK_FALSE(RetroSystemAdder::Add(f.stack, *f.container, f.table, {"snes", "zx81"}).has_value());
    CHECK(f.container->Children().empty());
    CHECK(f.stack.Count() == 0);

    REQUIRE(RetroSystemAdder::Add(f.stack, *f.container, f.table, {"snes"}).has_value());
    const auto again = RetroSystemAdder::Add(f.stack, *f.container, f.table, {"snes", "nes", "nes"});
    REQUIRE(again.has_value());
    CHECK(*again == 1);
    CHECK(f.Ids() == std::vector<std::string>{"snes", "nes"});
    CHECK(f.stack.Count() == 2);

    const auto none = RetroSystemAdder::Add(f.stack, *f.container, f.table, {});
    REQUIRE(none.has_value());
    CHECK(*none == 0);
    CHECK(f.stack.Count() == 2);
}
