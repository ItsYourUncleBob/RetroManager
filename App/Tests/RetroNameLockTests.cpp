// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <set>
#include <string>

#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperSystem.h"
#include "DDClass.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDRenameCommand.h"

using namespace GenericData;
using namespace RetroManager;

// The classes whose name the user cannot change (GD_NAME_READ_ONLY, a rule of the user interface only). The program names these nodes (a scraped
// system after its system, a scraped game after the game, a medium after its slot) and looks them up by that name. The lock is not inherited, so
// every concrete class carries it. Adding or removing a lock fails this test until the set is changed on purpose.
TEST_CASE("The name-locked classes are exactly the scraped nodes the program owns")
{
    const std::set<std::string> pinned = {"ScraperGame", "ScraperGameMedia", "ScraperSystem", "ScraperSystemMedia"};
    std::set<std::string> locked;
    for (const DDClass* cls : GDDescription::Instance().Classes())
        if ((cls->InheritsFrom("GDItem") || cls->InheritsFrom("GDComponent")) && !cls->Name().starts_with("GD") && cls->NameReadOnly())
            locked.insert(cls->Name());
    CHECK(locked == pinned);
    // A game, a system of the table and the containers stay renamable or fixed as before.
    CHECK_FALSE(GDDescription::Instance().FindClass("RetroGame")->NameReadOnly());
    CHECK_FALSE(GDDescription::Instance().FindClass("ScraperMedia")->NameReadOnly());
}

TEST_CASE("Code can still rename a name-locked scraped node, with undo")
{
    ScraperGame game;
    game.SetName("Mystic Quest");
    REQUIRE(game.Class().NameReadOnly());
    REQUIRE(game.Rename("Mystic Quest 2").has_value());
    CHECK(game.Name() == "Mystic Quest 2");
    auto command = GDRenameCommand::Create(game, "Mystic Quest 3");
    REQUIRE(command.has_value());
    GDCommandStack stack;
    stack.Execute(std::move(*command));
    CHECK(game.Name() == "Mystic Quest 3");
    stack.Undo();
    CHECK(game.Name() == "Mystic Quest 2");
}
