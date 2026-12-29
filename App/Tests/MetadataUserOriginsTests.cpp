// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Data/Games/RetroGame.h"
#include "GDSetPropertyCommand.h"
#include "Scraper/Metadata/MetadataUserOrigins.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::optional<MetadataOrigin> OriginOf(const RetroGame& game, const std::string& field)
{
    for (const auto& [name, origin] : game.MetadataOrigins())
        if (name == field)
            return origin;
    return std::nullopt;
}

} // namespace

TEST_CASE("Only the text fields a scrape can fill can be the user's")
{
    for (const char* field : {"Name", "Description", "Rating", "ReleaseDate", "Developer", "Publisher", "Genre", "Players", "Family"})
        CHECK(MetadataUserOrigins::IsTextField(field));
    for (const char* other : {"IsIncluded", "RomPath", "Tags", "MetadataOrigins", "Region", ""})
        CHECK_FALSE(MetadataUserOrigins::IsTextField(other));
}

TEST_CASE("MarkUserCommand sets the origin User and is null when it is User already or the property is no text field")
{
    TestScrapeFixture f("MetaUserMark");
    RetroGame* game = f.AddGame("Alpha");
    GenericData::GDCommandStack& stack = f.project.Stack();

    CHECK(MetadataUserOrigins::MarkUserCommand(*game, "RomPath") == nullptr);
    CHECK(MetadataUserOrigins::MarkUserCommand(*game, "Tags") == nullptr);

    auto edit = GenericData::GDSetPropertyCommand::Create(*game, "Description", GenericData::Value::From(std::string("typed")));
    REQUIRE(edit.has_value());
    const std::size_t before = stack.Count();
    stack.Execute(std::move(*edit));
    CHECK(stack.Count() == before + 1);
    // A command run through the stack alone does not touch the origins (only the editor's own edits bring the companion).
    CHECK_FALSE(OriginOf(*game, "Description").has_value());

    auto mark = MetadataUserOrigins::MarkUserCommand(*game, "Description");
    REQUIRE(mark != nullptr);
    stack.Execute(std::move(mark));
    CHECK(OriginOf(*game, "Description") == MetadataOrigin::User);
    CHECK(MetadataUserOrigins::IsUser(*game, "Description"));
    CHECK(MetadataUserOrigins::MarkUserCommand(*game, "Description") == nullptr);
    CHECK(MetadataUserOrigins::UserFieldCount(*game) == 1);
}

TEST_CASE("Forget User Edits removes the User origins of the text fields in one undo step, keeps the values and the other origins")
{
    TestScrapeFixture f("MetaUserForget");
    RetroGame* alpha = f.AddGame("Alpha");
    RetroGame* bravo = f.AddGame("Bravo");
    RetroGame* charlie = f.AddGame("Charlie");
    GenericData::GDCommandStack& stack = f.project.Stack();
    alpha->SetDescription("alpha text");
    alpha->SetDeveloper("alpha dev");
    alpha->MetadataOriginsMutable().emplace_back("Description", MetadataOrigin::User);
    alpha->MetadataOriginsMutable().emplace_back("Developer", MetadataOrigin::User);
    alpha->MetadataOriginsMutable().emplace_back("Genre", MetadataOrigin::ScrapedLaunchBox);
    bravo->SetPlayers("1-2");
    bravo->MetadataOriginsMutable().emplace_back("Players", MetadataOrigin::User);
    charlie->MetadataOriginsMutable().emplace_back("Genre", MetadataOrigin::Identified);

    CHECK(MetadataUserOrigins::UserFieldCount(*alpha) == 2);
    CHECK(MetadataUserOrigins::ForgetCommand(*charlie) == nullptr);

    const std::size_t before = stack.Count();
    const MetadataUserOrigins::ForgetResult result = MetadataUserOrigins::Forget(stack, {alpha, bravo, charlie});
    CHECK(result.games == 2);
    CHECK(result.fields == 3);
    CHECK(stack.Count() == before + 1);
    CHECK(stack.UndoText().find("Forget User Edits: 3 field(s) of 2 game(s)") != std::string::npos);
    CHECK_FALSE(OriginOf(*alpha, "Description").has_value());
    CHECK_FALSE(OriginOf(*alpha, "Developer").has_value());
    CHECK(OriginOf(*alpha, "Genre") == MetadataOrigin::ScrapedLaunchBox);
    CHECK_FALSE(OriginOf(*bravo, "Players").has_value());
    CHECK(OriginOf(*charlie, "Genre") == MetadataOrigin::Identified);
    CHECK(alpha->Description() == "alpha text");
    CHECK(bravo->Players() == "1-2");

    stack.Undo();
    CHECK(OriginOf(*alpha, "Description") == MetadataOrigin::User);
    CHECK(OriginOf(*bravo, "Players") == MetadataOrigin::User);
    stack.Redo();
    CHECK_FALSE(OriginOf(*alpha, "Description").has_value());

    // nothing left: no step
    const std::size_t count = stack.Count();
    CHECK(MetadataUserOrigins::Forget(stack, {alpha, bravo, charlie}).games == 0);
    CHECK(stack.Count() == count);
}
