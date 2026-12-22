// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "GDRemoveCommand.h"
#include "Support/TestFolder.h"
#include "Support/TestProjectBuilder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

std::string ReadAll(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    std::ostringstream text;
    text << stream.rdbuf();
    return text.str();
}

template <class T>
T* FindById(GDDocument& document, UniqueId id)
{
    return dynamic_cast<T*>(document.Find(id));
}

} // namespace

TEST_CASE("A project with two systems writes the main file and one file per system")
{
    const TestFolder folder("Layout");
    TestProjectBuilder built(TestProjectMode::Small);
    built.Save(folder.Path(), "Small");

    CHECK(fs::exists(folder.Path() / "Small.gddata.json"));
    CHECK(fs::exists(folder.Path() / "Systems" / "snes.retrosystem.json"));
    CHECK(fs::exists(folder.Path() / "Systems" / "nes.retrosystem.json"));
    CHECK(fs::exists(folder.Path() / "Scraped" / "snes.scrapersystem.json"));
    CHECK(fs::exists(folder.Path() / "Scraped" / "nes.scrapersystem.json"));

    // The games live in the system files, not in the main file.
    const std::string mainFile = ReadAll(folder.Path() / "Small.gddata.json");
    CHECK(mainFile.find("Example Quest") == std::string::npos);
    CHECK(mainFile.find("\"RetroSystem\"") == std::string::npos);
    CHECK(ReadAll(folder.Path() / "Systems" / "snes.retrosystem.json").find("Example Quest") != std::string::npos);
    CHECK(ReadAll(folder.Path() / "Systems" / "nes.retrosystem.json").find("Demo Puzzle") != std::string::npos);
    CHECK(ReadAll(folder.Path() / "Scraped" / "snes.scrapersystem.json").find("Sample Racer") != std::string::npos);
}

TEST_CASE("References across files survive save and load")
{
    const TestFolder folder("References");
    TestProjectBuilder built(TestProjectMode::Small);
    const TestProjectBuilder::Parts& parts = built.Items();
    built.Save(folder.Path(), "Small");

    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());

    auto* scrapedSnes = FindById<ScraperSystem>(loaded, parts.scrapedSnes->Id());
    auto* scrapedQuest = FindById<ScraperGame>(loaded, parts.scrapedQuest->Id());
    REQUIRE(scrapedSnes != nullptr);
    REQUIRE(scrapedQuest != nullptr);
    // ScraperSystem (Scraped/snes) -> RetroSystem (Systems/snes), ScraperGame -> RetroGame.
    CHECK(scrapedSnes->System() == FindById<RetroSystem>(loaded, parts.snes->Id()));
    CHECK(scrapedSnes->System() != nullptr);
    CHECK(scrapedQuest->Game() == FindById<RetroGame>(loaded, parts.quest->Id()));
    CHECK(scrapedQuest->Game() != nullptr);
    CHECK(scrapedQuest->Game()->Name() == "Example Quest");

    // ScraperGameMedia -> its media config, ScraperGameMixConfig -> MixImage, MixLayer -> its media source, RetroGame -> source.
    auto* media = dynamic_cast<ScraperGameMedia*>(scrapedQuest->Children().front().get());
    REQUIRE(media != nullptr);
    CHECK(media->ConfigRef() == FindById<ScraperGameMediaConfig>(loaded, parts.boxSlot->Id()));
    CHECK(media->ConfigRef() != nullptr);
    auto* layer = FindById<MixLayer>(loaded, parts.logoLayer->Id());
    REQUIRE(layer != nullptr);
    CHECK(dynamic_cast<MixGameMediaSource*>(layer->MediaConfig()) != nullptr);
    bool foundMixConfig = false;
    for (GDObject* object : loaded.Root()->Subtree())
    {
        if (auto* mixConfig = dynamic_cast<ScraperGameMixConfig*>(object))
        {
            foundMixConfig = true;
            CHECK(mixConfig->Mix() == FindById<MixImage>(loaded, parts.mix->Id()));
            CHECK(mixConfig->Mix() != nullptr);
        }
    }
    CHECK(foundMixConfig);
    auto* quest = FindById<RetroGame>(loaded, parts.quest->Id());
    REQUIRE(quest != nullptr);
    REQUIRE(quest->SourceForRom() != nullptr);
    CHECK(std::string(quest->SourceForRom()->Class().Name()) == "RetroFolderSource");
    CHECK(std::string(quest->SourceForImagePath()->Class().Name()) == "RetroImageSource");
}

TEST_CASE("Deleting a RetroGame clears the reference of its ScraperGame and undo restores it")
{
    TestProjectBuilder built(TestProjectMode::Small);
    GDDocument& document = built.Document();
    const TestProjectBuilder::Parts& parts = built.Items();
    document.MarkSaved();
    ScraperGame* scraped = parts.scrapedQuest;
    RetroGame* quest = parts.quest;
    const UniqueId questId = quest->Id();
    REQUIRE(scraped->Game() == quest);

    GDCommandStack stack;
    auto command = GDRemoveCommand::Create(*quest);
    REQUIRE(command.has_value());
    stack.Execute(std::move(*command));
    CHECK(scraped->Game() == nullptr);
    CHECK(scraped->GameRef().id.IsNull());
    CHECK(document.Find(questId) == nullptr);

    stack.Undo();
    CHECK(scraped->Game() == quest);
    CHECK(scraped->GameRef().id == questId);
    CHECK(document.Find(questId) == quest);

    stack.Redo();
    CHECK(scraped->Game() == nullptr);
    stack.Undo();
    CHECK(scraped->Game() == quest);
}
