// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "DDClass.h"
#include "GDDescription.h"
#include "GDItem.h"
#include "GDRegistry.h"
#include "Data/Games/RetroFilesSource.h"
#include "Data/RetroApplication.h"
#include "JsonParser.h"

using namespace GenericData;

namespace
{

struct ChildRule
{
    const char* parent;
    std::vector<std::string> children; // empty: the class takes no children (a leaf)
};

// Plan 5.1 / survey 4.1: exactly these children for each concrete item class.
const std::vector<ChildRule>& Rules()
{
    static const std::vector<ChildRule> rules = {
        {"RetroProject", {"GamesData", "ScraperData", "Destinations"}},
        {"GamesData", {"GamesConfig", "RetroSystems"}},
        {"GamesConfig", {"RetroImageSource", "RetroFolderSource"}},
        {"RetroImageSource", {"MetaDataMapEntry"}},
        {"RetroFolderSource", {"MetaDataMapEntry"}},
        {"MetaDataMapEntry", {}},
        {"RetroSystems", {"RetroSystem"}},
        {"RetroSystem", {"RetroGame"}},
        {"RetroGame", {}},
        {"ScraperData", {"ScraperConfig", "ScrapedData", "MixData"}},
        {"ScraperConfig", {"ScraperSystemConfig"}},
        {"ScraperSystemConfig", {"ScraperGameConfig", "ScraperSystemMediaConfig"}},
        {"ScraperGameConfig", {"ScraperGameMediaConfig", "ScraperGameMixConfig"}},
        {"ScraperGameMediaConfig", {"ScraperGameMediaFallback", "ScraperSystemMediaFallback", "StaticFileFallback"}},
        {"ScraperSystemMediaConfig", {"ScraperSystemMediaFallback", "StaticFileFallback"}},
        {"ScraperGameMixConfig", {}},
        {"ScraperGameMediaFallback", {}},
        {"ScraperSystemMediaFallback", {}},
        {"StaticFileFallback", {}},
        {"ScrapedData", {"ScraperSystem"}},
        {"ScraperSystem", {"ScraperGame", "ScraperSystemMedia"}},
        {"ScraperGame", {"ScraperGameMedia"}},
        {"ScraperGameMedia", {}},
        {"ScraperSystemMedia", {}},
        {"MixData", {"MixImage", "ScraperStaticImageConfig", "MixMediaSources"}},
        {"MixMediaSources", {"MixGameMediaSource", "MixSystemMediaSource"}},
        {"MixGameMediaSource", {"ScraperGameMediaFallback", "ScraperSystemMediaFallback", "StaticFileFallback"}},
        {"MixSystemMediaSource", {"ScraperSystemMediaFallback", "StaticFileFallback"}},
        {"ScraperStaticImageConfig", {}},
        {"MixImage", {"MixLayer", "MixImageFallback"}},
        {"MixImageFallback", {"MixLayer"}},
        {"MixLayer", {"MixLayer", "ImageClip", "ImageResize", "ImageTransform", "MixGameMediaSource", "MixSystemMediaSource"}},
        {"ImageClip", {}},
        {"ImageResize", {}},
        {"ImageTransform", {}},
        {"Destinations", {"Destination"}},
        {"Destination", {}},
    };
    return rules;
}

const char* const AbstractClasses[] = {"RetroFilesSource", "ScraperMediaConfig", "MediaFallback", "GameMediaSourceConfig",
                                       "SystemMediaSourceConfig", "ScraperMedia", "MixCanvas", "ImageOperation"};
const char* const ComponentClasses[] = {"MixTransform", "MixDisplay"};

} // namespace

TEST_CASE("Every parent class allows exactly the children of the plan")
{
    const GDDescription& description = GDDescription::Instance();
    for (const ChildRule& rule : Rules())
    {
        const DDClass* cls = description.FindClass(rule.parent);
        REQUIRE_MESSAGE(cls != nullptr, rule.parent);
        CHECK_MESSAGE(cls->IsAbstract() == false, rule.parent);
        if (rule.children.empty())
        {
            CHECK_MESSAGE(cls->IsLeaf(), rule.parent << " should be a leaf");
            continue;
        }
        CHECK_MESSAGE(!cls->IsLeaf(), rule.parent);
        std::vector<std::string> actual;
        for (const DDClass* child : cls->AllowedChildren())
            actual.push_back(child->Name());
        std::vector<std::string> expected = rule.children;
        std::ranges::sort(actual);
        std::ranges::sort(expected);
        CHECK_MESSAGE(actual == expected, rule.parent);
    }
}

TEST_CASE("A source has its import and write settings, off by default")
{
    for (const char* name : {"RetroImageSource", "RetroFolderSource"})
    {
        const DDClass* cls = GDDescription::Instance().FindClass(name);
        REQUIRE(cls != nullptr);
        auto object = GDRegistry::Instance().CreateItem(name, CreateMode::New);
        REQUIRE(object.has_value());
        const auto* source = dynamic_cast<const RetroManager::RetroFilesSource*>(object->get());
        REQUIRE(source != nullptr);
        CHECK_FALSE(source->GameListIsComplete());
        CHECK_FALSE(source->SkipEntriesWithoutDescription());
        CHECK_FALSE(source->NeverWriteIntoSource());
        CHECK_FALSE(source->NewGamesNotIncluded());
    }
}

TEST_CASE("The registry refuses a child class a parent does not allow")
{
    auto games = GDRegistry::Instance().CreateItem("GamesData", CreateMode::New);
    auto game = GDRegistry::Instance().CreateItem("RetroGame", CreateMode::New);
    auto config = GDRegistry::Instance().CreateItem("GamesConfig", CreateMode::New);
    REQUIRE(games.has_value());
    REQUIRE(game.has_value());
    REQUIRE(config.has_value());
    CHECK_FALSE((*games)->CanAddChild(**game).has_value());
    CHECK((*games)->CanAddChild(**config).has_value());
    auto systems = GDRegistry::Instance().CreateItem("RetroSystems", CreateMode::New);
    auto mixLayer = GDRegistry::Instance().CreateItem("MixLayer", CreateMode::New);
    REQUIRE(systems.has_value());
    REQUIRE(mixLayer.has_value());
    CHECK_FALSE((*systems)->CanAddChild(**mixLayer).has_value());
}

TEST_CASE("Abstract bases are abstract, components are components, own files are set")
{
    const GDDescription& description = GDDescription::Instance();
    for (const char* name : AbstractClasses)
    {
        const DDClass* cls = description.FindClass(name);
        REQUIRE_MESSAGE(cls != nullptr, name);
        CHECK_MESSAGE(cls->IsAbstract(), name);
    }
    for (const char* name : ComponentClasses)
    {
        const DDClass* cls = description.FindClass(name);
        REQUIRE_MESSAGE(cls != nullptr, name);
        CHECK_MESSAGE(cls->Kind() == DDClassKind::Component, name);
    }
    CHECK(description.FindClass("RetroSystem")->OwnFile() == "Systems/{Name}.retrosystem.json");
    CHECK(description.FindClass("ScraperSystem")->OwnFile() == "Scraped/{Name}.scrapersystem.json");
    CHECK(description.FindClass("RetroGame")->OwnFile().empty());
    // The layer's components are required, so a new layer has them.
    auto layer = GDRegistry::Instance().CreateItem("MixLayer", CreateMode::New);
    REQUIRE(layer.has_value());
    CHECK((*layer)->FindComponent("Transform") != nullptr);
    CHECK((*layer)->FindComponent("Display") != nullptr);
}

TEST_CASE("Every RetroManager class is accounted for, has an icon and every property a group and a tooltip")
{
    const GDDescription& description = GDDescription::Instance();

    // The icon names the library ships: Manifest.json names and the keys of Remap.json.
    std::vector<std::string> icons;
    const std::filesystem::path iconFolder = std::filesystem::path(GD_ASSETS_ROOT) / "Icons";
    const auto manifest = JsonParser::ParseFile(iconFolder / "Manifest.json");
    REQUIRE(manifest.has_value());
    for (const JsonValue& name : manifest->Find("names")->Items())
        icons.emplace_back(name.AsString());
    const auto remap = JsonParser::ParseFile(iconFolder / "Remap.json");
    REQUIRE(remap.has_value());
    for (const auto& [key, value] : remap->Members())
        icons.push_back(key);

    // The application's own icons: the keys of its Remap.json, each with a file of both sizes.
    const std::filesystem::path appIcons = std::filesystem::path(RETRO_ASSETS_DIR) / "Icons";
    const auto appRemap = JsonParser::ParseFile(appIcons / "Remap.json");
    REQUIRE(appRemap.has_value());
    for (const auto& [key, value] : appRemap->Members())
    {
        icons.push_back(key);
        for (const char* size : {"20", "24"})
        {
            const std::filesystem::path file = appIcons / size / (std::string(value.AsString()) + ".svg");
            CHECK_MESSAGE(std::filesystem::exists(file), "missing application icon file for " << key << " at size " << size);
        }
    }
    CHECK(std::filesystem::exists(appIcons / "AppIcon.svg"));

    std::vector<std::string> known;
    for (const ChildRule& rule : Rules())
        known.push_back(rule.parent);
    for (const char* name : AbstractClasses)
        known.push_back(name);
    for (const char* name : ComponentClasses)
        known.push_back(name);

    std::size_t checked = 0;
    for (const DDClass* cls : description.Classes())
    {
        const bool ours = cls->InheritsFrom("GDItem") || cls->InheritsFrom("GDComponent");
        if (!ours || cls->Name() == "GDItem" || cls->Name() == "GDProject" || cls->Name() == "GDComponent")
            continue;
        ++checked;
        const bool isKnown = std::ranges::find(known, cls->Name()) != known.end();
        CHECK_MESSAGE(isKnown, "class not covered by the tests: " << cls->Name());
        if (cls->IsAbstract())
            continue;
        if (cls->Kind() != DDClassKind::Component)
        {
            CHECK_MESSAGE(!cls->Icon().empty(), cls->Name() << " has no icon");
            const bool iconExists = std::ranges::find(icons, cls->Icon()) != icons.end();
            CHECK_MESSAGE(iconExists, cls->Name() << " uses the unknown icon " << cls->Icon());
        }
    }
    for (const DDClass* cls : description.Classes())
    {
        if (!(cls->InheritsFrom("GDItem") || cls->InheritsFrom("GDComponent")) || cls->Name().starts_with("GD"))
            continue;
        for (const DDProperty* property : cls->OwnProperties())
        {
            CHECK_MESSAGE(!property->Group().empty(), cls->Name() << "." << property->Name() << " has no group");
            CHECK_MESSAGE(!property->ToolTip().empty(), cls->Name() << "." << property->Name() << " has no tooltip");
        }
    }
    CHECK(checked == known.size());
}

TEST_CASE("The application is registered with the data classes")
{
    CHECK(GDDescription::Instance().App() == RetroManager::RetroApplication::Name);
}
