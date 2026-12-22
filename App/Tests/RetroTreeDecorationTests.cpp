// The tree decoration of the games side: the three GDItem virtuals of RetroSystem and RetroGame, the included-game counts and their
// cache on GamesData. UI-free; the columns and the tree model are in Ui/RetroTreeColumnsTests.cpp.
#define _CRT_SECURE_NO_WARNINGS

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"
#include "GDAddChildCommand.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDMoveCommand.h"
#include "GDRegistry.h"
#include "GDRemoveCommand.h"
#include "GDSetPropertyCommand.h"
#include "Support/TestProjectBuilder.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// The small project (snes: Example Quest included, Sample Racer excluded; nes: Demo Puzzle) with a command stack.
struct DecorationWorld
{
    TestProjectBuilder built{TestProjectMode::Small};
    GDCommandStack stack;
    GamesData* games = nullptr;

    DecorationWorld()
    {
        stack.SetMergeWindow(std::chrono::milliseconds(0));
        for (const std::unique_ptr<GDItem>& child : built.Document().Root()->Children())
        {
            if (auto* data = dynamic_cast<GamesData*>(child.get()))
                games = data;
        }
        REQUIRE(games != nullptr);
    }

    const TestProjectBuilder::Parts& Parts() const { return built.Items(); }

    void SetIncluded(GDObject& object, bool included)
    {
        auto command = GDSetPropertyCommand::Create(object, "IsIncluded", Value::From(included));
        REQUIRE(command.has_value());
        stack.Execute(std::move(*command));
    }

    RetroGame* AddGame(RetroSystem& system, const std::string& name, bool included)
    {
        auto created = GDRegistry::Instance().CreateItem("RetroGame", CreateMode::New);
        REQUIRE(created.has_value());
        std::unique_ptr<GDItem> item = std::move(*created);
        item->SetName(name);
        REQUIRE(item->SetProperty("IsIncluded", Value::From(included)).has_value());
        auto command = GDAddChildCommand::Create(system, std::move(item));
        REQUIRE(command.has_value());
        GDItem* added = (*command)->Item();
        stack.Execute(std::move(*command));
        return static_cast<RetroGame*>(added);
    }
};

std::string GamesText(const GDItem& item)
{
    return item.TreeCell(RetroTreeColumns::Games).text;
}

bool HasX(const GDItem& item)
{
    const GDTreeCell cell = item.TreeCell(RetroTreeColumns::Included);
    return cell.icon == "close" && !cell.colorToken.empty() && cell.text.empty();
}

bool IsBlank(const GDTreeCell& cell)
{
    return cell.text.empty() && cell.icon.empty() && cell.colorToken.empty();
}

} // namespace

TEST_CASE("The column ids are the names the editor declares")
{
    CHECK(RetroTreeColumns::Included == "included");
    CHECK(RetroTreeColumns::Games == "games");
}

TEST_CASE("A system answers the three tree virtuals from its own IsIncluded")
{
    RetroSystem system;
    system.SetIsIncluded(true);
    CHECK(system.IsEffectivelyIncluded());
    CHECK(IsBlank(system.TreeCell(RetroTreeColumns::Included)));
    CHECK_FALSE(system.IsDimmedInTree());
    CHECK(system.IsActiveInTree());

    system.SetIsIncluded(false);
    CHECK_FALSE(system.IsEffectivelyIncluded());
    CHECK(HasX(system));
    CHECK(system.IsDimmedInTree());
    CHECK_FALSE(system.IsActiveInTree());
    CHECK(system.TreeCell(RetroTreeColumns::Games).text.empty());
    CHECK(IsBlank(system.TreeCell("unknown")));
}

TEST_CASE("A game is effectively included when it and its system are, in every combination")
{
    for (const bool systemIncluded : {true, false})
    {
        for (const bool gameIncluded : {true, false})
        {
            auto system = std::make_unique<RetroSystem>();
            system->SetIsIncluded(systemIncluded);
            auto game = std::make_unique<RetroGame>();
            game->SetIsIncluded(gameIncluded);
            RetroGame* gamePointer = game.get();
            system->AddLoadedChild(std::move(game));

            const bool effective = systemIncluded && gameIncluded;
            CAPTURE(systemIncluded);
            CAPTURE(gameIncluded);
            CHECK(gamePointer->IsEffectivelyIncluded() == effective);
            CHECK(HasX(*gamePointer) == !effective);
            CHECK(gamePointer->IsDimmedInTree() == !effective);
            CHECK(gamePointer->IsActiveInTree() == effective);
            CHECK(IsBlank(gamePointer->TreeCell(RetroTreeColumns::Games)));
            if (effective)
                CHECK(IsBlank(gamePointer->TreeCell(RetroTreeColumns::Included)));
            // The system answers for itself only.
            CHECK(system->IsEffectivelyIncluded() == systemIncluded);
        }
    }
    // A game that is in no system counts as being in an included one.
    RetroGame loose;
    loose.SetIsIncluded(true);
    CHECK(loose.IsEffectivelyIncluded());
}

TEST_CASE("Other items are blank, active and not dimmed")
{
    DecorationWorld world;
    CHECK(IsBlank(world.built.Document().Root()->TreeCell(RetroTreeColumns::Included)));
    CHECK(world.built.Document().Root()->IsActiveInTree());
    CHECK_FALSE(world.built.Document().Root()->IsDimmedInTree());
    CHECK(IsBlank(world.games->TreeCell(RetroTreeColumns::Included)));
    CHECK(world.games->IsActiveInTree());
    CHECK_FALSE(world.games->IsDimmedInTree());
}

TEST_CASE("The sample shows an excluded game and counts the included ones")
{
    DecorationWorld world;
    const auto& parts = world.Parts();
    CHECK(GamesText(*parts.snes) == "1");
    CHECK(GamesText(*parts.nes) == "1");
    CHECK(GamesText(*world.games) == "2");
    CHECK(HasX(*parts.racer));
    CHECK_FALSE(HasX(*parts.quest));
    CHECK_FALSE(HasX(*parts.puzzle));
}

TEST_CASE("The counts follow a command, undo and redo of a game's IsIncluded")
{
    DecorationWorld world;
    const auto& parts = world.Parts();
    REQUIRE(GamesText(*world.games) == "2"); // fills the cache

    world.SetIncluded(*parts.racer, true);
    CHECK(GamesText(*parts.snes) == "2");
    CHECK(GamesText(*world.games) == "3");
    CHECK_FALSE(HasX(*parts.racer));

    world.stack.Undo();
    CHECK(GamesText(*parts.snes) == "1");
    CHECK(GamesText(*world.games) == "2");
    CHECK(HasX(*parts.racer));

    world.stack.Redo();
    CHECK(GamesText(*parts.snes) == "2");
    CHECK(GamesText(*world.games) == "3");

    world.SetIncluded(*parts.quest, false);
    CHECK(GamesText(*parts.snes) == "1");
    CHECK(GamesText(*world.games) == "2");
}

TEST_CASE("The counts follow a game added, removed and moved to another system")
{
    DecorationWorld world;
    const auto& parts = world.Parts();
    REQUIRE(GamesText(*world.games) == "2");

    RetroGame* added = world.AddGame(*parts.nes, "Another Demo", true);
    CHECK(GamesText(*parts.nes) == "2");
    CHECK(GamesText(*world.games) == "3");
    world.stack.Undo();
    CHECK(GamesText(*parts.nes) == "1");
    CHECK(GamesText(*world.games) == "2");
    world.stack.Redo();
    CHECK(GamesText(*world.games) == "3");

    auto move = GDMoveCommand::Create(*added, *parts.snes);
    REQUIRE(move.has_value());
    world.stack.Execute(std::move(*move));
    CHECK(GamesText(*parts.nes) == "1");
    CHECK(GamesText(*parts.snes) == "2");
    CHECK(GamesText(*world.games) == "3");

    auto remove = GDRemoveCommand::Create(*parts.quest);
    REQUIRE(remove.has_value());
    world.stack.Execute(std::move(*remove));
    CHECK(GamesText(*parts.snes) == "1");
    CHECK(GamesText(*world.games) == "2");
    world.stack.Undo();
    CHECK(GamesText(*parts.snes) == "2");
    CHECK(GamesText(*world.games) == "3");

    // An excluded game added changes no count.
    world.AddGame(*parts.snes, "Excluded One", false);
    CHECK(GamesText(*parts.snes) == "2");
    CHECK(GamesText(*world.games) == "3");
}

TEST_CASE("Toggling a system changes its own cell, its games and the total")
{
    DecorationWorld world;
    const auto& parts = world.Parts();
    REQUIRE(GamesText(*world.games) == "2");

    world.SetIncluded(*parts.snes, false);
    CHECK(GamesText(*parts.snes).empty());
    CHECK(HasX(*parts.snes));
    CHECK(HasX(*parts.quest)); // included itself, but its system is not
    CHECK(parts.quest->IsDimmedInTree());
    CHECK_FALSE(parts.quest->IsActiveInTree());
    CHECK(GamesText(*parts.nes) == "1");
    CHECK(GamesText(*world.games) == "1");

    world.stack.Undo();
    CHECK(GamesText(*parts.snes) == "1");
    CHECK_FALSE(HasX(*parts.quest));
    CHECK(GamesText(*world.games) == "2");
    world.stack.Redo();
    CHECK(GamesText(*world.games) == "1");
}

TEST_CASE("Systems added and removed change the total")
{
    DecorationWorld world;
    const auto& parts = world.Parts();
    REQUIRE(GamesText(*world.games) == "2");

    auto remove = GDRemoveCommand::Create(*parts.nes);
    REQUIRE(remove.has_value());
    world.stack.Execute(std::move(*remove));
    CHECK(GamesText(*world.games) == "1");
    world.stack.Undo();
    CHECK(GamesText(*world.games) == "2");
}

TEST_CASE("A GamesData outside a document is counted afresh on every ask")
{
    auto data = std::make_unique<GamesData>();
    auto systems = GDRegistry::Instance().CreateItem("RetroSystems", CreateMode::New);
    REQUIRE(systems.has_value());
    auto system = std::make_unique<RetroSystem>();
    system->SetIsIncluded(true);
    RetroSystem* systemPointer = system.get();
    (*systems)->AddLoadedChild(std::move(system));
    auto game = std::make_unique<RetroGame>();
    game->SetIsIncluded(true);
    RetroGame* gamePointer = game.get();
    systemPointer->AddLoadedChild(std::move(game));
    data->AddLoadedChild(std::move(*systems));

    CHECK(GamesText(*data) == "1");
    gamePointer->SetIsIncluded(false); // the typed setter: nothing announces it, and nothing is kept
    CHECK(GamesText(*data) == "0");
}
