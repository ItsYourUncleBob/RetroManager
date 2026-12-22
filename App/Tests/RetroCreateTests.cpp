// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "Data/RetroProject.h"
#include "GDCreateCompleters.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "GDSerializer.h"
#include "Support/TestFolder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::vector<std::string> ChildClasses(const GDItem& item)
{
    std::vector<std::string> names;
    for (const auto& child : item.Children())
        names.emplace_back(child->Class().Name());
    return names;
}

const GDItem* ChildOfClass(const GDItem& item, const std::string& className)
{
    for (const auto& child : item.Children())
    {
        if (child->Class().Name() == className)
            return child.get();
    }
    return nullptr;
}

} // namespace

TEST_CASE("A new project is created with its fixed containers")
{
    // As File > New does: through the registry, which calls OnCreated on the root.
    std::unique_ptr<RetroProject> project = GDRegistry::Instance().Create<RetroProject>(CreateMode::New);
    CHECK(ChildClasses(*project) == std::vector<std::string>{"GamesData", "ScraperData", "Destinations"});

    const GDItem* games = ChildOfClass(*project, "GamesData");
    const GDItem* scraper = ChildOfClass(*project, "ScraperData");
    const GDItem* destinations = ChildOfClass(*project, "Destinations");
    REQUIRE(games != nullptr);
    REQUIRE(scraper != nullptr);
    REQUIRE(destinations != nullptr);
    CHECK(ChildClasses(*games) == std::vector<std::string>{"GamesConfig", "RetroSystems"});
    CHECK(ChildClasses(*scraper) == std::vector<std::string>{"ScraperConfig", "ScrapedData", "MixData"});
    CHECK(destinations->Children().empty());
    const GDItem* mix = ChildOfClass(*scraper, "MixData");
    REQUIRE(mix != nullptr);
    CHECK(ChildClasses(*mix) == std::vector<std::string>{"MixMediaSources"});
    CHECK(ChildOfClass(*games, "RetroSystems")->Children().empty());
}

TEST_CASE("A new project is saved and loaded with its containers")
{
    const TestFolder folder("NewProject");
    {
        GDDocument document("New");
        REQUIRE(document.SetRoot(GDRegistry::Instance().Create<RetroProject>(CreateMode::New)).has_value());
        document.SetPath(folder.Path() / "New.gddata.json");
        REQUIRE(GDSerializer(GDDescription::Instance()).Save(document).has_value());
    }
    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    CHECK(ChildClasses(*loaded.Root()) == std::vector<std::string>{"GamesData", "ScraperData", "Destinations"});
    CHECK(ChildOfClass(*ChildOfClass(*loaded.Root(), "ScraperData"), "MixData")->Children().size() == 1);
}

TEST_CASE("The completers give a container added under a parent its parts")
{
    GDDocument document("Completers");
    REQUIRE(document.SetRoot(GDRegistry::Instance().Create<RetroProject>(CreateMode::New)).has_value());
    GDItem& root = *document.Root();

    // Created the way the tree's Add Child does: a bare item, then the completers, then the add.
    auto scraper = GDRegistry::Instance().CreateItem("ScraperData", CreateMode::New);
    REQUIRE(scraper.has_value());
    CHECK((*scraper)->Children().empty());
    GDCreateCompleters::Complete(**scraper, document, root);
    CHECK(ChildClasses(**scraper) == std::vector<std::string>{"ScraperConfig", "ScrapedData", "MixData"});
    CHECK(ChildClasses(*ChildOfClass(**scraper, "MixData")) == std::vector<std::string>{"MixMediaSources"});

    auto games = GDRegistry::Instance().CreateItem("GamesData", CreateMode::New);
    REQUIRE(games.has_value());
    GDCreateCompleters::Complete(**games, document, root);
    CHECK(ChildClasses(**games) == std::vector<std::string>{"GamesConfig", "RetroSystems"});

    // Items without fixed parts are left alone.
    auto system = GDRegistry::Instance().CreateItem("RetroSystem", CreateMode::New);
    REQUIRE(system.has_value());
    GDCreateCompleters::Complete(**system, document, root);
    CHECK((*system)->Children().empty());
}
