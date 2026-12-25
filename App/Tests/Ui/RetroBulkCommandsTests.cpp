// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "GDSetPropertyCommand.h"
#include "Curation/BulkCommandNames.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroTreeColumns.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Menus/GDEMenuModel.h"
#include "GDDescription.h"
#include "Options/GDEOptionsStore.h"
#include "Support/TestLogCapture.h"
#include "Tree/GDEProjectTree.h"
#include "UiImportFixture.h"
#include "Views/RetroBulkCommands.h"
#include "Views/RetroOptions.h"
#include "Views/RetroServiceCommands.h"
#include "Widgets/GDEButton.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// Imports the two snes games ("Folder Quest" and "Other Game") with the Import Data command.
void ImportGames(UiImportFixture& f)
{
    f.ui.editor->Selection().Clear();
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.WaitForJobs());
    REQUIRE(f.ChildCount("Games/Systems/snes") == 2);
}

RetroGame& Game(UiImportFixture& f, std::string_view path)
{
    return dynamic_cast<RetroGame&>(f.ui.Find(path));
}

std::string ShownCount(UiImportFixture& f)
{
    return dynamic_cast<GamesData&>(f.ui.Find("Games")).TreeCell(RetroTreeColumns::Games).text;
}

const GDEMenuItem* FindSubmenu(const GDEMenuModel& model, std::string_view title)
{
    for (const GDEMenuItem& item : model.Items())
    {
        if (item.kind == GDEMenuItem::Kind::Submenu && item.label == title)
            return &item;
    }
    return nullptr;
}

} // namespace

TEST_CASE("The bulk commands are registered, have no default chords and are in the Curation submenu of the Collection menu")
{
    UiImportFixture f;
    for (BulkCommandKind kind : RetroBulkCommands::Kinds)
    {
        GDECommand* command = f.ui.editor->Application().Commands().Find(BulkCommandNames::Id(kind));
        REQUIRE(command != nullptr);
        CHECK(command->Label() == BulkCommandNames::Label(kind));
        CHECK_FALSE(command->Description().empty());
        CHECK(command->DefaultChord().empty());
    }
    GDEMenuModel model;
    f.extensions->BuildMenu("Collection", model);
    const GDEMenuItem* curation = FindSubmenu(model, RetroBulkCommands::MenuTitle);
    REQUIRE(curation != nullptr);
    std::vector<std::string> ids;
    for (const GDEMenuItem& item : curation->children)
    {
        if (item.kind == GDEMenuItem::Kind::Command)
            ids.push_back(item.commandId);
    }
    CHECK(ids.size() == RetroBulkCommands::Kinds.size());
    for (BulkCommandKind kind : RetroBulkCommands::Kinds)
        CHECK(std::ranges::count(ids, std::string(BulkCommandNames::Id(kind))) == 1);
}

TEST_CASE("The system's context menu offers the five main bulk commands, a game's none")
{
    UiImportFixture f;
    ImportGames(f);
    auto context = [&f](std::string_view path)
    {
        auto* item = dynamic_cast<GDItem*>(GDEObjectPathResolver::Resolve(*f.ui.document, path));
        REQUIRE(item != nullptr);
        f.ui.editor->Selection().Set({item});
        f.ui.Settle();
        GDEMenuModel menu;
        f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", menu);
        std::vector<std::string> ids;
        for (const GDEMenuItem& entry : menu.Items())
            ids.push_back(entry.commandId);
        return ids;
    };
    const std::vector<std::string> system = context("Games/Systems/snes");
    for (BulkCommandKind kind : {BulkCommandKind::IncludeAll, BulkCommandKind::ExcludeAll, BulkCommandKind::ExcludeLowRated, BulkCommandKind::OrderAlphabetically,
                                 BulkCommandKind::OrderByRanking})
        CHECK(std::ranges::count(system, std::string(BulkCommandNames::Id(kind))) == 1);
    CHECK(std::ranges::count(system, std::string(BulkCommandNames::Id(BulkCommandKind::CopyFavorites))) == 0);
    const std::vector<std::string> game = context("Games/Systems/snes/Folder Quest");
    CHECK(std::ranges::count(game, std::string(BulkCommandNames::Id(BulkCommandKind::ExcludeAll))) == 0);
}

TEST_CASE("The bulk commands need a selection and are disabled while a job runs")
{
    UiImportFixture f;
    ImportGames(f);
    RetroBulkCommands& bulk = f.extensions->Bulk();
    f.ui.editor->Selection().Clear();
    f.ui.Settle();
    for (BulkCommandKind kind : RetroBulkCommands::Kinds)
        CHECK_FALSE(bulk.CanRun(kind));
    // A selection of the Games Config (neither a system nor a game) is not enough either.
    f.ui.Select("Games/Games Config");
    CHECK_FALSE(bulk.CanRun(BulkCommandKind::ExcludeAll));

    f.ui.Select("Games/Systems/snes");
    for (BulkCommandKind kind : RetroBulkCommands::Kinds)
        CHECK(bulk.CanRun(kind));
    // A game: the property commands work on it, the ordering commands on its system.
    f.ui.Select("Games/Systems/snes/Folder Quest");
    CHECK(bulk.CanRun(BulkCommandKind::ExcludeAll));
    CHECK(bulk.CanRun(BulkCommandKind::OrderAlphabetically));
    CHECK(bulk.RequestFor(BulkCommandKind::ExcludeAll).games.size() == 1);
    CHECK(bulk.RequestFor(BulkCommandKind::OrderAlphabetically).systems.size() == 1);
    // A container selects the systems below it.
    f.ui.Select("Games/Systems");
    CHECK(bulk.RequestFor(BulkCommandKind::ExcludeAll).systems.size() == 2);

    f.ui.Select("Games/Systems/snes");
    f.extensions->Services().ImportData();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    CHECK_FALSE(bulk.CanRun(BulkCommandKind::ExcludeAll));
    REQUIRE(f.WaitForJobs());
    CHECK(bulk.CanRun(BulkCommandKind::ExcludeAll));
}

TEST_CASE("Exclude All and Include All run from the command, log a line per system, update the counts and are one undo step each")
{
    UiImportFixture f;
    ImportGames(f);
    RetroBulkCommands& bulk = f.extensions->Bulk();
    TestLogCapture log;
    f.ui.Select("Games/Systems/snes");
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    const std::string before = ShownCount(f);

    GDECommand* exclude = f.ui.editor->Application().Commands().Find(BulkCommandNames::Id(BulkCommandKind::ExcludeAll));
    REQUIRE(exclude != nullptr);
    CHECK(exclude->IsEnabled());
    exclude->Execute();
    f.ui.Settle();
    CHECK_FALSE(Game(f, "Games/Systems/snes/Folder Quest").IsIncluded());
    CHECK_FALSE(Game(f, "Games/Systems/snes/Other Game").IsIncluded());
    CHECK(ShownCount(f) == "0");
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "snes: 2 excluded, 0 already excluded") == 1);
    CHECK(log.Count(LogLevel::Info, "Exclude All: 2 of 2 games changed") == 1);
    CHECK(bulk.LastResult().gamesChanged == 2);
    // The game's own tree cell shows the X.
    CHECK(Game(f, "Games/Systems/snes/Folder Quest").TreeCell(RetroTreeColumns::Included).icon == "close");

    // Again: nothing to change, no undo step.
    exclude->Execute();
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "Exclude All: nothing to change") == 1);

    f.ui.editor->Stack().Undo();
    f.ui.Settle();
    CHECK(ShownCount(f) == before);
    CHECK(Game(f, "Games/Systems/snes/Folder Quest").IsIncluded());
    f.ui.editor->Stack().Redo();
    CHECK(ShownCount(f) == "0");

    f.ui.Select("Games/Systems/snes");
    bulk.IncludeAll();
    CHECK(ShownCount(f) == "2");
}

TEST_CASE("A plan above the synchronous limit runs as a job under the progress dialog, in one undo step")
{
    UiImportFixture f;
    ImportGames(f);
    RetroBulkCommands& bulk = f.extensions->Bulk();
    bulk.SetSynchronousLimit(1);
    f.ui.Select("Games/Systems/snes");
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    TestLogCapture log;
    bulk.ExcludeAll();
    REQUIRE(f.extensions->Services().Jobs().IsBusy());
    REQUIRE(f.extensions->Services().Jobs().Dialog() != nullptr);
    CHECK(f.extensions->Services().Jobs().Dialog()->Title() == "Exclude All");
    CHECK_FALSE(bulk.CanRun(BulkCommandKind::IncludeAll));
    REQUIRE(f.WaitForJobs());
    f.Pump(5);
    CHECK_FALSE(Game(f, "Games/Systems/snes/Folder Quest").IsIncluded());
    CHECK(f.ui.editor->Stack().Position() == undoBefore + 1);
    CHECK(log.Count(LogLevel::Info, "snes: 2 excluded") == 1);
    CHECK(bulk.LastResult().gamesChanged == 2);
    f.ui.editor->Stack().Undo();
    CHECK(Game(f, "Games/Systems/snes/Folder Quest").IsIncluded());
}

TEST_CASE("Cancelling the progress dialog of a bulk command leaves the project as it was")
{
    UiImportFixture f;
    ImportGames(f);
    RetroBulkCommands& bulk = f.extensions->Bulk();
    bulk.SetSynchronousLimit(1);
    f.ui.Select("Games/Systems/snes");
    const std::size_t undoBefore = f.ui.editor->Stack().Position();
    bulk.ExcludeAll();
    REQUIRE(f.extensions->Services().Jobs().Dialog() != nullptr);
    f.extensions->Services().Jobs().Dialog()->CancelButton()->Click();
    REQUIRE(f.WaitForJobs());
    f.Pump(5);
    // Cancelled in time, or the job had finished before the click landed: either way the state is consistent.
    const bool excluded = !Game(f, "Games/Systems/snes/Folder Quest").IsIncluded();
    CHECK(f.ui.editor->Stack().Position() == (excluded ? undoBefore + 1 : undoBefore));
    CHECK(Game(f, "Games/Systems/snes/Folder Quest").IsIncluded() != excluded);
    CHECK(Game(f, "Games/Systems/snes/Other Game").IsIncluded() != excluded);
}

TEST_CASE("Exclude Low Rated reads the options page: threshold, keep list and the unrated switch")
{
    UiImportFixture f;
    ImportGames(f);
    RetroOptions* options = f.ui.editor->OptionsStore().Get<RetroOptions>();
    REQUIRE(options != nullptr);
    CHECK(options->LowRatedBelow() == doctest::Approx(0.4f));
    CHECK(options->KeepCompanies() == BulkOptions::DefaultKeepCompanies());
    CHECK_FALSE(options->ExcludeUnrated());
    const BulkOptions defaults = RetroOptions::BulkOptionsOf(*f.ui.editor);
    CHECK(defaults.lowRatedBelow == doctest::Approx(0.4f));
    CHECK(defaults.keepCompanies.size() == 8);

    // Rate the two games through the document, then run the command with the options changed.
    RetroGame& quest = Game(f, "Games/Systems/snes/Folder Quest");
    RetroGame& other = Game(f, "Games/Systems/snes/Other Game");
    auto rate = [&f](RetroGame& game, float rating)
    {
        auto set = GDSetPropertyCommand::Create(game, "Rating", Value::From(rating));
        REQUIRE(set.has_value());
        f.ui.editor->Stack().Execute(std::move(*set));
    };
    rate(quest, 0.3f);
    rate(other, 0.9f);
    options->SetLowRatedBelow(0.95f);
    options->KeepCompaniesMutable().clear();
    f.ui.Select("Games/Systems/snes");
    f.extensions->Bulk().ExcludeLowRated();
    CHECK_FALSE(quest.IsIncluded());
    CHECK_FALSE(other.IsIncluded());
    f.ui.editor->Stack().Undo();
    options->KeepCompaniesMutable() = {"folder"};
    quest.SetDeveloper("Folder Works");
    f.extensions->Bulk().ExcludeLowRated();
    CHECK(quest.IsIncluded()); // kept: the developer holds a word of the keep list
    CHECK_FALSE(other.IsIncluded());
    options->SetLowRatedBelow(0.4f);
    options->KeepCompaniesMutable() = BulkOptions::DefaultKeepCompanies();
}

TEST_CASE("The Exclude Low Rated options start with the old tool's values and survive a save and a read")
{
    UiImportFixture f;
    RetroOptions* options = f.ui.editor->OptionsStore().Get<RetroOptions>();
    REQUIRE(options != nullptr);
    CHECK_FALSE(f.ui.editor->OptionsStore().WasStored("RetroOptions"));
    CHECK(options->LowRatedBelow() == doctest::Approx(0.4f));
    CHECK(options->KeepCompanies() == std::vector<std::string>{"Nintendo", "Sega", "Namco", "Capcom", "Atari", "SNK", "Taito", "Data East"});
    CHECK_FALSE(options->ExcludeUnrated());

    options->SetLowRatedBelow(0.65f);
    options->SetExcludeUnrated(true);
    options->KeepCompaniesMutable() = {"Made-Up Games", "Example Soft"};
    REQUIRE(f.ui.editor->OptionsStore().Save().has_value());

    // A second store over the same settings reads the record back, as the next start does.
    GDEOptionsStore second(f.ui.editor->Settings(), GDDescription::Instance());
    REQUIRE(second.AddPage("Retro Manager", "", "RetroOptions"));
    CHECK(second.WasStored("RetroOptions"));
    const RetroOptions* read = second.Get<RetroOptions>();
    REQUIRE(read != nullptr);
    CHECK(read->LowRatedBelow() == doctest::Approx(0.65f));
    CHECK(read->ExcludeUnrated());
    CHECK(read->KeepCompanies() == std::vector<std::string>{"Made-Up Games", "Example Soft"});

    // An emptied list stays empty (it is not replaced by the default again).
    options->KeepCompaniesMutable().clear();
    REQUIRE(f.ui.editor->OptionsStore().Save().has_value());
    GDEOptionsStore third(f.ui.editor->Settings(), GDDescription::Instance());
    REQUIRE(third.AddPage("Retro Manager", "", "RetroOptions"));
    CHECK(third.Get<RetroOptions>()->KeepCompanies().empty());
}
