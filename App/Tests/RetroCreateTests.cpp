// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "Data/RetroProject.h"
#include "GDCreateCompleters.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDRegistry.h"
#include "GDRemoveCommand.h"
#include "GDRenameCommand.h"
#include "GDSerializer.h"
#include "Support/TestFolder.h"
#include "Support/TestNewProject.h"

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

std::vector<std::string> ChildNames(const GDItem& item)
{
    std::vector<std::string> names;
    for (const auto& child : item.Children())
        names.emplace_back(child->Name());
    return names;
}

GDItem* ChildOfClass(const GDItem& item, const std::string& className)
{
    for (const auto& child : item.Children())
    {
        if (child->Class().Name() == className)
            return child.get();
    }
    return nullptr;
}

// Checks the whole fixed structure of a project, every container exactly once, with its fixed item name (the class says it in OnCreated(); it is not the class name for these nine).
void CheckFixedStructure(const GDItem& project)
{
    CHECK(ChildClasses(project) == std::vector<std::string>{"GamesData", "ScraperData", "Destinations"});
    CHECK(ChildNames(project) == std::vector<std::string>{"Games", "Scraper", "Destinations"});

    const GDItem* games = ChildOfClass(project, "GamesData");
    const GDItem* scraper = ChildOfClass(project, "ScraperData");
    REQUIRE(games != nullptr);
    REQUIRE(scraper != nullptr);
    CHECK(ChildNames(*games) == std::vector<std::string>{"Games Config", "Systems"});
    CHECK(ChildClasses(*games) == std::vector<std::string>{"GamesConfig", "RetroSystems"});
    CHECK(ChildNames(*scraper) == std::vector<std::string>{"Scraper Config", "Scraped Data", "Mixes"});
    CHECK(ChildClasses(*scraper) == std::vector<std::string>{"ScraperConfig", "ScrapedData", "MixData"});
    const GDItem* mix = ChildOfClass(*scraper, "MixData");
    REQUIRE(mix != nullptr);
    CHECK(ChildNames(*mix) == std::vector<std::string>{"Mix Media Sources"});
    CHECK(ChildClasses(*mix) == std::vector<std::string>{"MixMediaSources"});
    CHECK(ChildOfClass(project, "Destinations")->Children().empty());
    CHECK(ChildOfClass(*games, "RetroSystems")->Children().empty());
}

// A project file that has none of the fixed containers (written by hand: an old or hand-edited file).
void WriteMinimalProject(const std::filesystem::path& folder)
{
    std::ofstream out(folder / "Bare.rmproj", std::ios::binary);
    out << "{\n"
           "  \"$format\": \"GD.Data\",\n"
           "  \"$formatVersion\": 1,\n"
           "  \"$app\": \"RetroManager\",\n"
           "  \"$descriptionVersion\": 1,\n"
           "  \"$breakingVersion\": 1,\n"
           "  \"$root\": {\n"
           "    \"$type\": \"RetroProject\",\n"
           "    \"$id\": \"0x0001000000000001\",\n"
           "    \"$name\": \"Bare\",\n"
           "    \"$order\": \"0x0000000000000000\",\n"
           "    \"ProjectName\": \"Bare project\",\n"
           "    \"$children\": []\n"
           "  }\n"
           "}\n";
}

} // namespace

TEST_CASE("A new project is created with its fixed containers exactly once")
{
    GDDocument document("New");
    std::unique_ptr<RetroProject> project = TestNewProject::Create(document);
    CheckFixedStructure(*project);
}

TEST_CASE("A new project is saved and loaded with its containers")
{
    const TestFolder folder("NewProject");
    {
        GDDocument document("New");
        REQUIRE(document.SetRoot(TestNewProject::Create(document)).has_value());
        document.SetPath(folder.Path() / "New.rmproj");
        REQUIRE(GDSerializer(GDDescription::Instance()).Save(document).has_value());
    }
    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    CheckFixedStructure(*loaded.Root());
}

TEST_CASE("A project file saved without the containers loads with them and is not modified")
{
    const TestFolder folder("BareProject");
    WriteMinimalProject(folder.Path());

    GDDocument loaded("Bare");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    CheckFixedStructure(*loaded.Root());
    CHECK_FALSE(loaded.IsDirty());
}

TEST_CASE("A container added under a parent is completed by the library")
{
    GDDocument document("Completers");
    REQUIRE(document.SetRoot(TestNewProject::Create(document)).has_value());
    GDItem& root = *document.Root();

    // As the tree's Add Child does: a bare item, then the completion, then the add (a second one is refused: it is fixed).
    auto games = GDRegistry::Instance().CreateItem("GamesData", CreateMode::New);
    REQUIRE(games.has_value());
    CHECK((*games)->Children().empty());
    GDCreateCompleters::Complete(**games, document, root);
    CHECK(ChildClasses(**games) == std::vector<std::string>{"GamesConfig", "RetroSystems"});
    CHECK_FALSE(root.CanAddChild(**games).has_value());

    // Items without fixed parts are left alone.
    auto system = GDRegistry::Instance().CreateItem("RetroSystem", CreateMode::New);
    REQUIRE(system.has_value());
    GDCreateCompleters::Complete(**system, document, root);
    CHECK((*system)->Children().empty());
}

TEST_CASE("The fixed containers cannot be removed or renamed")
{
    GDDocument document("Fixed");
    REQUIRE(document.SetRoot(TestNewProject::Create(document)).has_value());
    GDItem& root = *document.Root();

    std::vector<GDItem*> containers;
    for (const char* name : {"GamesData", "ScraperData", "Destinations"})
        containers.push_back(ChildOfClass(root, name));
    containers.push_back(ChildOfClass(*containers[0], "GamesConfig"));
    containers.push_back(ChildOfClass(*containers[0], "RetroSystems"));
    containers.push_back(ChildOfClass(*containers[1], "ScraperConfig"));
    containers.push_back(ChildOfClass(*containers[1], "ScrapedData"));
    GDItem* mixData = ChildOfClass(*containers[1], "MixData");
    containers.push_back(mixData);
    containers.push_back(ChildOfClass(*mixData, "MixMediaSources"));
    CHECK(containers.size() == 9);
    for (GDItem* container : containers)
    {
        REQUIRE(container != nullptr);
        INFO(container->Class().Name());
        CHECK(container->Class().IsFixed());
        CHECK_FALSE(GDRemoveCommand::Create(*container).has_value());
        CHECK_FALSE(GDRenameCommand::Create(*container, "Other").has_value());
    }
}
