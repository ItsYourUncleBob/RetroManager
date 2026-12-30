// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "DDClass.h"
#include "DDProperty.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Support/TestFolder.h"
#include "Support/TestProjectBuilder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Every data class of RetroManager (concrete, abstract and component) and the properties tagged read-only: the markup that keeps the user from editing a
// property in the property panel and the table (code may still write it). Adding or removing a tag fails the test below until this table is changed on
// purpose. A derived class lists the properties it inherits.
const std::map<std::string, std::set<std::string>>& ReadOnlyTable()
{
    static const std::map<std::string, std::set<std::string>> table = {
        {"Destination", {"LastExport"}},
        {"Destinations", {}},
        {"GameMediaSourceConfig", {}},
        {"GamesConfig", {}},
        {"GamesData", {}},
        {"ImageClip", {}},
        {"ImageOperation", {}},
        {"ImageResize", {}},
        {"ImageTransform", {}},
        {"MediaFallback", {}},
        {"MetaDataMapEntry", {}},
        {"MixCanvas", {}},
        {"MixData", {}},
        {"MixDisplay", {}},
        {"MixGameMediaSource", {}},
        {"MixImage", {}},
        {"MixImageFallback", {}},
        {"MixLayer", {}},
        {"MixMediaSources", {}},
        {"MixSystemMediaSource", {}},
        {"MixTransform", {}},
        {"RetroFilesSource", {}},
        {"RetroFolderSource", {}},
        {"RetroGame", {"MetadataOrigins", "Crc32", "Md5", "Sha1", "CheevosHash", "CheevosId", "IdentifiedName", "IdentifiedBy", "DumpStatus",
            "IsFavorite", "IsHidden", "IsKidGame", "PlayCount", "LastPlayed", "GameTime", "MultiDisk", "SourceForRom", "SourceForImagePath",
            "SourceForThumbnailPath", "SourceForMarqueePath", "SourceForFanartPath", "SourceForBoxbackPath", "SourceForBezelPath",
            "SourceForMapPath", "SourceForMixPath", "SourceForTitleshotPath", "SourceForWheelPath", "SourceForMagazinePath",
            "SourceForCartridgePath", "SourceForBoxartPath", "SourceForVideoPath", "SourceForManualPath"}},
        {"RetroImageSource", {}},
        {"RetroProject", {}},
        {"RetroSystem", {}},
        {"RetroSystems", {}},
        {"ScrapedData", {}},
        {"ScraperConfig", {}},
        {"ScraperData", {}},
        {"ScraperGame", {"Game", "CacheName"}},
        {"ScraperGameConfig", {}},
        {"ScraperGameMedia", {"SourceUrl", "Crc", "Region", "FileSize", "Source", "StorageLocation", "MediaType", "ConfigRef", "HasAlternatives"}},
        {"ScraperGameMediaConfig", {}},
        {"ScraperGameMediaFallback", {}},
        {"ScraperGameMixConfig", {}},
        {"ScraperMedia", {"SourceUrl", "Crc", "Region", "FileSize", "Source", "StorageLocation"}},
        {"ScraperMediaConfig", {}},
        {"ScraperStaticImageConfig", {}},
        {"ScraperSystem", {"System"}},
        {"ScraperSystemConfig", {}},
        {"ScraperSystemMedia", {"SourceUrl", "Crc", "Region", "FileSize", "Source", "StorageLocation", "MediaType"}},
        {"ScraperSystemMediaConfig", {}},
        {"ScraperSystemMediaFallback", {}},
        {"StaticFileFallback", {}},
        {"SystemMediaSourceConfig", {}},
    };
    return table;
}

std::set<std::string> ReadOnlyOf(const DDClass& cls)
{
    std::set<std::string> names;
    for (const DDProperty* property : cls.AllProperties())
        if (property->ReadOnly())
            names.insert(std::string(property->Name()));
    return names;
}

std::string Joined(const std::set<std::string>& names)
{
    std::string text;
    for (const std::string& name : names)
        text += (text.empty() ? "" : " ") + name;
    return text;
}

} // namespace

TEST_CASE("The read-only properties of every data class are exactly the pinned set")
{
    const GDDescription& description = GDDescription::Instance();
    std::set<std::string> seen;
    for (const DDClass* cls : description.Classes())
    {
        if (!(cls->InheritsFrom("GDItem") || cls->InheritsFrom("GDComponent")) || cls->Name().starts_with("GD"))
            continue;
        const std::string name = cls->Name();
        seen.insert(name);
        const auto pinned = ReadOnlyTable().find(name);
        REQUIRE_MESSAGE(pinned != ReadOnlyTable().end(), name << " is not in the read-only table");
        CHECK_MESSAGE(ReadOnlyOf(*cls) == pinned->second, name << ": read-only now '" << Joined(ReadOnlyOf(*cls)) << "', pinned '" << Joined(pinned->second) << "'");
        // No class is read-only as a whole.
        CHECK_MESSAGE(!cls->ClassReadOnly(), name << " is a read-only class");
    }
    for (const auto& [name, properties] : ReadOnlyTable())
        CHECK_MESSAGE(seen.contains(name), name << " is in the table but is not a data class");
}

TEST_CASE("The text fields of a game and the other properties the user may edit are not read-only")
{
    const DDClass* game = GDDescription::Instance().FindClass("RetroGame");
    REQUIRE(game != nullptr);
    for (const char* name : {"Name", "Description", "Developer", "Publisher", "Genre", "Rating", "ReleaseDate", "Players", "Region", "Language", "Family"})
    {
        const DDProperty* property = game->FindProperty(name);
        if (property != nullptr)
            CHECK_MESSAGE(!property->ReadOnly(), name << " must stay editable");
    }
    const DDProperty* description = game->FindProperty("Description");
    REQUIRE(description != nullptr);
    CHECK_FALSE(description->ReadOnly());
    // Left to the user to decide.
    CHECK_FALSE(GDDescription::Instance().FindClass("ScraperGameMedia")->FindProperty("Locked")->ReadOnly());
    // StorageLocation of scraped media is read-only (the user decided in the third round); the application writes it.
    CHECK(GDDescription::Instance().FindClass("ScraperMedia")->FindProperty("StorageLocation")->ReadOnly());
    CHECK_FALSE(GDDescription::Instance().FindClass("ScraperGame")->FindProperty("ScreenScraperGameId")->ReadOnly());
    CHECK_FALSE(GDDescription::Instance().FindClass("RetroSystem")->FindProperty("System")->ReadOnly());
}

TEST_CASE("A tag on the base class applies to both derived classes, and references take the tag")
{
    const GDDescription& description = GDDescription::Instance();
    for (const char* derived : {"ScraperGameMedia", "ScraperSystemMedia"})
        for (const char* name : {"SourceUrl", "Crc", "Region", "FileSize", "Source", "StorageLocation", "MediaType"})
        {
            const DDProperty* property = description.FindClass(derived)->FindProperty(name);
            REQUIRE_MESSAGE(property != nullptr, derived << "." << name);
            CHECK_MESSAGE(property->ReadOnly(), derived << "." << name);
        }
    const DDProperty* game = description.FindClass("ScraperGame")->FindProperty("Game");
    const DDProperty* system = description.FindClass("ScraperSystem")->FindProperty("System");
    REQUIRE(game != nullptr);
    REQUIRE(system != nullptr);
    CHECK(game->Reference() == DDReferenceKind::Reference);
    CHECK(system->Reference() == DDReferenceKind::Reference);
    CHECK(game->ReadOnly());
    CHECK(system->ReadOnly());
}

TEST_CASE("Code writes every newly tagged property through its setter, SetProperty and a command, and the values survive save and load")
{
    const TestFolder folder("ReadOnlyWrites");
    TestProjectBuilder built(TestProjectMode::EveryProperty);
    const TestProjectBuilder::Parts& parts = built.Items();
    REQUIRE(parts.scrapedQuest != nullptr);
    REQUIRE(parts.scrapedSnes != nullptr);
    ScraperGameMedia* gameMedia = nullptr;
    for (const auto& child : parts.scrapedQuest->Children())
        if (gameMedia == nullptr)
            gameMedia = dynamic_cast<ScraperGameMedia*>(child.get());
    ScraperSystemMedia* systemMedia = nullptr;
    for (const auto& child : parts.scrapedSnes->Children())
        if (systemMedia == nullptr)
            systemMedia = dynamic_cast<ScraperSystemMedia*>(child.get());
    REQUIRE(gameMedia != nullptr);
    REQUIRE(systemMedia != nullptr);
    GDCommandStack stack;

    // 1. the typed setters
    gameMedia->SetSourceUrl("https://example.invalid/a.png");
    gameMedia->SetCrc("0A0B0C0D");
    gameMedia->SetRegion("eu");
    gameMedia->SetFileSize(4321);
    gameMedia->SetSource(MediaSource::ScreenScraper);
    gameMedia->SetMediaType(GameImageMediaType::BoxBack);
    gameMedia->SetHasAlternatives(true);
    systemMedia->SetMediaType(SystemImageMediaType::SystemLogo);
    CHECK(gameMedia->HasAlternatives());

    // 2. SetProperty
    REQUIRE(gameMedia->SetProperty("HasAlternatives", Value::From(false)).has_value());
    CHECK_FALSE(gameMedia->HasAlternatives());
    REQUIRE(gameMedia->SetProperty("Region", Value::From(std::string("jp"))).has_value());
    CHECK(gameMedia->Region() == "jp");
    REQUIRE(systemMedia->SetProperty("FileSize", Value::From(std::uint64_t(99))).has_value());
    CHECK(systemMedia->FileSize() == 99);

    // 3. a command: execute, undo, redo
    auto command = GDSetPropertyCommand::Create(*gameMedia, "HasAlternatives", Value::From(true));
    REQUIRE(command.has_value());
    stack.Execute(std::move(*command));
    CHECK(gameMedia->HasAlternatives());
    stack.Undo();
    CHECK_FALSE(gameMedia->HasAlternatives());
    stack.Redo();
    CHECK(gameMedia->HasAlternatives());
    {
        GDTransaction transaction(stack, "Set Crc");
        auto crc = GDSetPropertyCommand::Create(*gameMedia, "Crc", Value::From(std::string("FFEEDDCC")));
        REQUIRE(crc.has_value());
        transaction.Execute(std::move(*crc));
        transaction.Commit();
    }
    CHECK(gameMedia->Crc() == "FFEEDDCC");
    // The two references through their typed setters (the object stays the same: the ids survive the round trip).
    parts.scrapedQuest->SetGameRef(ObjectRef{parts.quest->Id(), parts.quest});
    parts.scrapedSnes->SetSystemRef(ObjectRef{parts.snes->Id(), parts.snes});
    REQUIRE(parts.scrapedQuest->SetProperty("Game", Value(*parts.scrapedQuest->Class().FindProperty("Game")->Handler(), ObjectRef{parts.quest->Id(), parts.quest})).has_value());

    // Save and load.
    built.Save(folder.Path(), "ReadOnly");
    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    const GDObject* again = loaded.Find(gameMedia->Id());
    REQUIRE(again != nullptr);
    const auto* media = dynamic_cast<const ScraperGameMedia*>(again);
    REQUIRE(media != nullptr);
    CHECK(media->HasAlternatives());
    CHECK(media->Crc() == "FFEEDDCC");
    CHECK(media->Region() == "jp");
    CHECK(media->SourceUrl() == "https://example.invalid/a.png");
    CHECK(media->FileSize() == 4321);
    CHECK(media->Source() == MediaSource::ScreenScraper);
    CHECK(media->MediaType() == GameImageMediaType::BoxBack);
    const auto* system = dynamic_cast<const ScraperSystemMedia*>(loaded.Find(systemMedia->Id()));
    REQUIRE(system != nullptr);
    CHECK(system->FileSize() == 99);
    const auto* game = dynamic_cast<const ScraperGame*>(loaded.Find(parts.scrapedQuest->Id()));
    REQUIRE(game != nullptr);
    CHECK(game->GameRef().id == parts.quest->Id());
}
