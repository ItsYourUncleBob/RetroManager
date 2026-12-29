// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "Binding/GDESelectionBinder.h"
#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "DDProperty.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Menus/GDEMenuModel.h"
#include "Panels/GDETablePanel.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"
#include "Scraper/Metadata/MetadataUserOrigins.h"
#include "Support/TestLogCapture.h"
#include "Support/TestMetadataData.h"
#include "Tree/GDEProjectTree.h"
#include "UiScrapeFixture.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

const char* NotFoundText = "Erreur : Jeu non trouv\xC3\xA9 !";

// The project of these tests: LaunchBox with text (Mystic Quest, Zeta Quest; Unknown Game is not in it) and, when asked for, ScreenScraper with an answer for Alpha only
// (every other game is "not found"); four games are included, "Quiet Game" is not.
struct MetaUi : UiScrapeFixture
{
    explicit MetaUi(const std::string& name, bool screenScraper = false) : UiScrapeFixture(name, false)
    {
        TestMetadataData::WriteLaunchBox(LaunchBoxFiles::FolderOf(data.cacheRoot));
        LaunchBoxImageIndexStore::Clear();
        if (screenScraper)
        {
            // a later route wins over an earlier one: the general answer first
            data.http.Route("ssuserInfos.php", TestScrapeHttp::Answer(200, TestScreenScraperAnswers::UserInfo()));
            data.http.Route("jeuInfos.php", TestScrapeHttp::Answer(404, NotFoundText));
            data.http.Route("romnom=Alpha.sfc", TestScrapeHttp::Answer(200, TestMetadataData::FullAnswer("101", "Alpha Title")));
        }
        data.AddGame("Mystic Quest");
        data.AddGame("Zeta Quest");
        data.AddGame("Unknown Game");
        data.AddGame("Quiet Game", nullptr, false);
        if (screenScraper)
            data.AddGame("Alpha");
    }

    RetroGame& Game(const std::string& name) { return dynamic_cast<RetroGame&>(ui.Find("Games/Systems/snes/" + name)); }
    std::size_t UndoCount() { return ui.editor->Stack().Position(); }
    std::string UndoText() { return ui.editor->Stack().UndoText(); }
};

std::optional<MetadataOrigin> OriginOf(const RetroGame& game, const std::string& field)
{
    for (const auto& [name, origin] : game.MetadataOrigins())
        if (name == field)
            return origin;
    return std::nullopt;
}

bool Enabled(MetaUi& f, std::string_view id)
{
    const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
    REQUIRE_MESSAGE(command != nullptr, "no command " << id);
    return command->IsEnabled();
}

bool Has(const std::vector<std::string>& list, std::string_view id)
{
    return std::find(list.begin(), list.end(), std::string(id)) != list.end();
}

GDETablePanel& TablePanel(MetaUi& f)
{
    auto* panel = dynamic_cast<GDETablePanel*>(f.ui.editor->PanelContent(GDEEditorApplication::TablePanelId));
    REQUIRE(panel != nullptr);
    return *panel;
}

} // namespace

TEST_SUITE("RetroMetadataCommands")
{
    TEST_CASE("the commands are in the Scrape submenu and in the context menus of the tree, with texts and no chords")
    {
        MetaUi f("UiMetaMenus");
        f.Open();
        const std::pair<std::string_view, const char*> expected[] = {{RetroScrapeCommands::ScrapeMetadataProjectId, "Scrape Project Metadata"},
                                                                     {RetroScrapeCommands::ScrapeMetadataSystemId, "Scrape System Metadata"},
                                                                     {RetroScrapeCommands::ScrapeMetadataGameId, "Scrape Game Metadata"},
                                                                     {RetroScrapeCommands::ForgetUserEditsId, "Forget User Edits"}};
        for (const auto& [id, label] : expected)
        {
            const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
            REQUIRE_MESSAGE(command != nullptr, "no command " << id);
            CHECK(command->Label() == label);
            CHECK(command->DefaultChord().empty());
            CHECK_FALSE(command->Description().empty());
        }
        GDEMenuModel model;
        f.extensions->BuildMenu("Collection", model);
        const GDEMenuItem* submenu = nullptr;
        for (const GDEMenuItem& item : model.Items())
            if (item.kind == GDEMenuItem::Kind::Submenu && item.label == RetroScrapeCommands::MenuTitle)
                submenu = &item;
        REQUIRE(submenu != nullptr);
        std::vector<std::string> ids;
        for (const GDEMenuItem& item : submenu->children)
            if (item.kind == GDEMenuItem::Kind::Command)
                ids.push_back(item.commandId);
        const auto at = [&](std::string_view id) { return std::find(ids.begin(), ids.end(), std::string(id)) - ids.begin(); };
        REQUIRE(Has(ids, RetroScrapeCommands::ScrapeMetadataProjectId));
        CHECK(at(RetroScrapeCommands::ScrapeSystemImagesId) < at(RetroScrapeCommands::ScrapeMetadataProjectId));
        CHECK(at(RetroScrapeCommands::ScrapeMetadataProjectId) < at(RetroScrapeCommands::ScrapeMetadataSystemId));
        CHECK(at(RetroScrapeCommands::ScrapeMetadataSystemId) < at(RetroScrapeCommands::ScrapeMetadataGameId));
        CHECK(at(RetroScrapeCommands::ScrapeMetadataGameId) < at(RetroScrapeCommands::ForgetUserEditsId));
        CHECK(at(RetroScrapeCommands::ForgetUserEditsId) < at(RetroScrapeCommands::FillScreenScraperCacheId));

        const auto contextIds = [&](std::string_view path) {
            f.ui.Select(path);
            GDEMenuModel context;
            f.ui.editor->ProjectTree()->BuildMenu("ProjectTreeContext", context);
            std::vector<std::string> result;
            for (const GDEMenuItem& item : context.Items())
                result.push_back(item.commandId);
            return result;
        };
        const std::vector<std::string> onSystems = contextIds("Games/Systems");
        CHECK(Has(onSystems, RetroScrapeCommands::ScrapeMetadataProjectId));
        CHECK_FALSE(Has(onSystems, RetroScrapeCommands::ScrapeMetadataGameId));
        const std::vector<std::string> onSystem = contextIds("Games/Systems/snes");
        CHECK(Has(onSystem, RetroScrapeCommands::ScrapeMetadataSystemId));
        CHECK_FALSE(Has(onSystem, RetroScrapeCommands::ScrapeMetadataGameId));
        const std::vector<std::string> onGame = contextIds("Games/Systems/snes/Mystic Quest");
        CHECK(Has(onGame, RetroScrapeCommands::ScrapeMetadataGameId));
        CHECK(Has(onGame, RetroScrapeCommands::ForgetUserEditsId));
        CHECK_FALSE(Has(onGame, RetroScrapeCommands::ScrapeMetadataSystemId));
    }

    TEST_CASE("enabled states: no project, no cache folder, the selection, user text, and a running job")
    {
        {
            UiFixture none(true, false);
            RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*none.editor);
            extensions.Scrape().SetEnvironment(ScrapeEnvironment());
            for (const std::string_view id : {RetroScrapeCommands::ScrapeMetadataProjectId, RetroScrapeCommands::ScrapeMetadataSystemId, RetroScrapeCommands::ScrapeMetadataGameId,
                                              RetroScrapeCommands::ForgetUserEditsId})
                CHECK_FALSE(none.editor->Application().Commands().Find(std::string(id))->IsEnabled());
        }
        {
            MetaUi noCache("UiMetaNoCache");
            noCache.Open(false);
            noCache.ui.Select("Games/Systems/snes/Mystic Quest");
            for (const std::string_view id : {RetroScrapeCommands::ScrapeMetadataProjectId, RetroScrapeCommands::ScrapeMetadataSystemId, RetroScrapeCommands::ScrapeMetadataGameId})
                CHECK_FALSE(Enabled(noCache, id));
            noCache.Scrape().ScrapeMetadataProject();
            CHECK_FALSE(noCache.Scrape().IsBusy());
        }
        MetaUi f("UiMetaEnabled");
        f.Open();
        f.ui.editor->Selection().Clear();
        f.ui.Settle();
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeMetadataProjectId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeMetadataSystemId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeMetadataGameId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ForgetUserEditsId));
        f.ui.Select("Games/Systems/snes");
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeMetadataSystemId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ScrapeMetadataGameId));
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeMetadataSystemId));
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeMetadataGameId));
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ForgetUserEditsId)); // nothing of the user's yet
        f.Game("Mystic Quest").MetadataOriginsMutable().emplace_back("Description", MetadataOrigin::User);
        CHECK(Enabled(f, RetroScrapeCommands::ForgetUserEditsId));

        // a running job disables all of them
        f.ui.editor->Selection().Clear();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        for (const std::string_view id : {RetroScrapeCommands::ScrapeMetadataProjectId, RetroScrapeCommands::ScrapeMetadataSystemId, RetroScrapeCommands::ScrapeMetadataGameId,
                                          RetroScrapeCommands::ForgetUserEditsId})
            CHECK_FALSE(Enabled(f, id));
        REQUIRE(f.WaitForRuns(1));
        CHECK(Enabled(f, RetroScrapeCommands::ScrapeMetadataProjectId));
    }

    TEST_CASE("Scrape Project Metadata works from LaunchBox alone: values and origins, one undo step, the report, and nothing changes the second time")
    {
        MetaUi f("UiMetaProject"); // no ScreenScraper answers at all: ScreenScraper cannot be used
        f.Open();
        TestLogCapture log;
        const std::size_t undoBefore = f.UndoCount();
        REQUIRE(f.Game("Mystic Quest").Developer().empty());

        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        CHECK(progress->Title() == "Scrape Project Metadata");
        CHECK(progress->IsCancellable());
        CHECK_FALSE(f.Scrape().CanScrapeMetadataProject());
        REQUIRE(f.WaitForRuns(1));

        const MetadataReport& report = f.Scrape().LastMetadata();
        INFO(f.Scrape().LastLogText());
        CHECK_FALSE(report.cancelled);
        CHECK(report.gamesInScope == 3); // Quiet Game is not included
        CHECK(report.gamesChanged == 2);
        CHECK(report.gamesNotFound == 1);
        REQUIRE(report.notFound.size() == 1);
        CHECK(report.notFound.front().find("Unknown Game") != std::string::npos);
        CHECK(report.perSource[1] == report.fieldsFilled); // all from LaunchBox
        CHECK(report.perSource[0] == 0);
        CHECK(f.Game("Mystic Quest").Developer() == "Example Works");
        CHECK(f.Game("Mystic Quest").Publisher() == "Fictional Games");
        CHECK_FALSE(f.Game("Mystic Quest").Description().empty());
        CHECK(OriginOf(f.Game("Mystic Quest"), "Developer") == MetadataOrigin::ScrapedLaunchBox);
        CHECK(f.Game("Zeta Quest").Developer() == "Zeta Team");
        CHECK(f.Game("Unknown Game").Developer().empty());
        CHECK(f.Game("Quiet Game").Description().empty()); // not included, not in scope

        // one undo step with a text that counts
        CHECK(f.UndoCount() == undoBefore + 1);
        CHECK(f.UndoText().find(std::format("Scrape Metadata: {} field(s) of {} game(s)", report.fieldsFilled, report.gamesChanged)) != std::string::npos);
        CHECK(f.ui.document->IsDirty());
        // the report
        CHECK(f.Scrape().LastLogText().starts_with("Scrape Metadata: 2 games changed"));
        CHECK(log.Count(LogLevel::Info, "Scrape Metadata: 2 games changed") == 1);
        CHECK(log.Count(LogLevel::Info, "Nothing found for 1 games, the first 1:") == 1);
        CHECK(log.Count(LogLevel::Info, "Developer: ") == 1);
        CHECK(log.Count(LogLevel::Info, "(one undo step)") == 1);
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Metadata: 2 games changed"));
        CHECK(log.Count(LogLevel::Error, "") == 0);

        // undo and redo restore the text and the origins together
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(f.Game("Mystic Quest").Developer().empty());
        CHECK_FALSE(OriginOf(f.Game("Mystic Quest"), "Developer").has_value());
        f.ui.editor->Stack().Redo();
        f.ui.Settle();
        CHECK(f.Game("Mystic Quest").Developer() == "Example Works");
        CHECK(OriginOf(f.Game("Mystic Quest"), "Developer") == MetadataOrigin::ScrapedLaunchBox);

        // a second run finds the same and changes nothing: no undo step, and a clean project stays clean
        REQUIRE(f.ui.editor->Documents().Save());
        f.ui.Settle();
        REQUIRE_FALSE(f.ui.document->IsDirty());
        const std::size_t undoAfter = f.UndoCount();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastMetadata().gamesChanged == 0);
        CHECK(f.Scrape().LastMetadata().fieldsFilled == 0);
        CHECK(f.UndoCount() == undoAfter);
        CHECK_FALSE(f.ui.document->IsDirty());
        CHECK(f.Scrape().LastStatus().starts_with("Scrape Metadata: 0 games changed, 0 fields filled"));
    }

    TEST_CASE("Scrape System Metadata and Scrape Game Metadata cover exactly their scope")
    {
        MetaUi f("UiMetaScopes");
        f.data.AddGame("Nes Quest", f.data.nes);
        f.Open();

        f.ui.Select("Games/Systems/snes");
        f.Scrape().ScrapeMetadataSystem();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.Scrape().LastMetadata().gamesInScope == 3); // the included games of snes only
        CHECK(f.UndoText().find("Scrape Metadata: ") != std::string::npos);

        // a selected game is scraped even when it is not included (and only that game)
        f.ui.Select("Games/Systems/snes/Quiet Game");
        f.Scrape().ScrapeMetadataGame();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastMetadata().gamesInScope == 1);
        CHECK(f.Scrape().LastMetadata().gamesChanged == 1);
        CHECK(f.Game("Quiet Game").Description() == "Only a description.");
        CHECK(OriginOf(f.Game("Quiet Game"), "Description") == MetadataOrigin::ScrapedLaunchBox);

        // nothing in scope is said in one line, with no job and no undo step
        f.ui.Select("Games/Systems/nes");
        const std::size_t undoBefore = f.UndoCount();
        f.Scrape().ScrapeMetadataSystem();
        REQUIRE(f.WaitForRuns(3));
        CHECK(f.UndoCount() == undoBefore);
    }

    TEST_CASE("ScreenScraper first, LaunchBox for the rest: the origins, the requests and the progress text")
    {
        MetaUi f("UiMetaBoth", true);
        f.Open();
        f.gated.Gate("jeuInfos.php", 0); // the answers wait, as a slow server does
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        REQUIRE(f.PumpUntil([&] { return f.gated.Waiting() > 0; }));
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        REQUIRE(f.PumpUntil([&] { return progress->StatusLabel() != nullptr && progress->StatusLabel()->Text().find("Metadata: ") != std::string::npos; }));
        const std::string label = progress->StatusLabel()->Text();
        CHECK(label.find(" of 4 games") != std::string::npos);
        CHECK(label.find("ScreenScraper: ") != std::string::npos);
        f.gated.Release();
        REQUIRE(f.WaitForRuns(1));

        const MetadataReport& report = f.Scrape().LastMetadata();
        INFO(f.Scrape().LastLogText());
        CHECK(report.requests == 4); // one per included game ScreenScraper has not stored an answer for
        CHECK(report.gamesFound == 3);
        CHECK(OriginOf(f.Game("Alpha"), "Developer") == MetadataOrigin::ScrapedScreenScraper);
        CHECK(f.Game("Alpha").Developer() == "Example Works");
        CHECK(f.Game("Alpha").Name() == "Alpha"); // names are off
        CHECK(OriginOf(f.Game("Mystic Quest"), "Developer") == MetadataOrigin::ScrapedLaunchBox);
        CHECK(report.perSource[0] > 0);
        CHECK(report.perSource[1] > 0);
        CHECK(f.Scrape().LastLogText().find("ScreenScraper: 4 requests") != std::string::npos);
    }

    TEST_CASE("ScrapeGameNames: off leaves the name, on takes the source's name and keeps the cache name")
    {
        MetaUi f("UiMetaNames", true);
        f.data.config->SetScrapeGameNames(true);
        f.Open();
        f.ui.Select("Games/Systems/snes/Alpha");
        f.Scrape().ScrapeMetadataGame();
        REQUIRE(f.WaitForRuns(1));
        INFO(f.Scrape().LastLogText());
        CHECK(f.Game("Alpha Title").Name() == "Alpha Title");
        CHECK(OriginOf(f.Game("Alpha Title"), "Name") == MetadataOrigin::ScrapedScreenScraper);
        CHECK(f.Scrape().LastMetadata().namesChanged == 1);
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(f.Game("Alpha").Name() == "Alpha");
        CHECK_FALSE(OriginOf(f.Game("Alpha"), "Name").has_value());
    }

    TEST_CASE("Cancel applies what the run has found, says so, and leaves a consistent project")
    {
        MetaUi f("UiMetaCancel", true);
        f.Open();
        f.gated.Gate("jeuInfos.php", 0);
        TestLogCapture log;
        const std::size_t undoBefore = f.UndoCount();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.PumpUntil([&] { return f.gated.Waiting() > 0; }));
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        REQUIRE(progress->CancelButton() != nullptr);
        progress->CancelButton()->Click();
        CHECK(progress->IsCancelling());
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.Scrape().LastMetadata().cancelled);
        CHECK(f.Scrape().LastLogText().find("; cancelled") != std::string::npos);
        CHECK(f.Scrape().LastStatus().find("cancelled") != std::string::npos);
        CHECK(f.UndoCount() == undoBefore + (f.Scrape().LastMetadata().changed ? 1u : 0u));
        CHECK(f.Game("Alpha").Developer().empty()); // its answer never arrived
        CHECK_FALSE(f.extensions->Services().Jobs().IsBusy());

        // the next run finishes the rest
        f.gated.Release();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.WaitForRuns(2));
        CHECK_FALSE(f.Scrape().LastMetadata().cancelled);
        CHECK(f.Game("Alpha").Developer() == "Example Works");
        CHECK(f.Game("Mystic Quest").Developer() == "Example Works");
    }

    TEST_CASE("Cancel before the job has started changes nothing")
    {
        MetaUi f("UiMetaCancelEarly");
        f.Open();
        const std::size_t undoBefore = f.UndoCount();
        f.Scrape().ScrapeMetadataProject();
        GDEProgressDialog* progress = f.extensions->Services().Jobs().Dialog();
        REQUIRE(progress != nullptr);
        progress->CancelButton()->Click();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.UndoCount() == undoBefore);
        CHECK_FALSE(f.ui.document->IsDirty());
    }

    TEST_CASE("a value typed in the property panel is the user's: one undo step with its origin, a slider drag stays one step, and a scrape leaves it alone")
    {
        MetaUi f("UiMetaUserEdit");
        f.Open();
        f.ui.editor->Stack().SetMergeWindow(std::chrono::seconds(10));
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        GDESelectionBinder& binder = f.ui.panel->Binder();
        const std::size_t before = f.UndoCount();

        REQUIRE(binder.Set("Description", Value::From(std::string("My own words"))));
        CHECK(f.UndoCount() == before + 1);
        CHECK(f.Game("Mystic Quest").Description() == "My own words");
        CHECK(OriginOf(f.Game("Mystic Quest"), "Description") == MetadataOrigin::User);
        // the origin is visible in the panel's Origins group
        const GDEBoundProperty* origins = binder.FindBound("MetadataOrigins");
        REQUIRE(origins != nullptr);
        CHECK(origins->property->Group() == "Origins");
        // undo restores value and origin together; redo brings both back
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(f.Game("Mystic Quest").Description().empty());
        CHECK_FALSE(OriginOf(f.Game("Mystic Quest"), "Description").has_value());
        f.ui.editor->Stack().Redo();
        f.ui.Settle();
        CHECK(OriginOf(f.Game("Mystic Quest"), "Description") == MetadataOrigin::User);

        // a slider drag (the rating written many times) is one step, and so is more typing in the same field
        const std::size_t beforeDrag = f.UndoCount();
        for (const float rating : {0.1f, 0.2f, 0.3f, 0.4f, 0.5f})
            REQUIRE(binder.Set("Rating", Value::From(rating)));
        CHECK(f.UndoCount() == beforeDrag + 1);
        CHECK(OriginOf(f.Game("Mystic Quest"), "Rating") == MetadataOrigin::User);
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(f.Game("Mystic Quest").Rating() == 0.0f);
        CHECK_FALSE(OriginOf(f.Game("Mystic Quest"), "Rating").has_value());
        CHECK(OriginOf(f.Game("Mystic Quest"), "Description") == MetadataOrigin::User); // the earlier step stays

        // a field that is no text field brings no origin; an edit that does not change the value makes no step
        const std::size_t beforeOther = f.UndoCount();
        REQUIRE(binder.Set("MakeFavorite", Value::From(true)));
        CHECK(f.UndoCount() == beforeOther + 1);
        CHECK_FALSE(OriginOf(f.Game("Mystic Quest"), "MakeFavorite").has_value());

        // the scrape fills the other fields and leaves the description alone
        f.ui.editor->Selection().Clear();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.Game("Mystic Quest").Description() == "My own words");
        CHECK(f.Game("Mystic Quest").Developer() == "Example Works");
        CHECK(OriginOf(f.Game("Mystic Quest"), "Description") == MetadataOrigin::User);
        CHECK(OriginOf(f.Game("Mystic Quest"), "Developer") == MetadataOrigin::ScrapedLaunchBox);

        // Forget User Edits gives it back: the value stays until the next scrape replaces it
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        REQUIRE(Enabled(f, RetroScrapeCommands::ForgetUserEditsId));
        const std::size_t beforeForget = f.UndoCount();
        f.Scrape().ForgetUserEdits();
        CHECK(f.UndoCount() == beforeForget + 1);
        CHECK(f.UndoText().find("Forget User Edits: 1 field(s) of 1 game(s)") != std::string::npos);
        CHECK(f.Game("Mystic Quest").Description() == "My own words");
        CHECK_FALSE(OriginOf(f.Game("Mystic Quest"), "Description").has_value());
        CHECK_FALSE(Enabled(f, RetroScrapeCommands::ForgetUserEditsId));
        f.ui.editor->Selection().Clear();
        f.Scrape().ScrapeMetadataProject();
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Game("Mystic Quest").Description() != "My own words");
        CHECK(OriginOf(f.Game("Mystic Quest"), "Description") == MetadataOrigin::ScrapedLaunchBox);
    }

    TEST_CASE("a value typed in a cell of the Table panel is the user's too: one undo step restores value and origin")
    {
        MetaUi f("UiMetaCellEdit");
        f.Open();
        f.ui.Select("Games/Systems/snes");
        GDETablePanel& table = TablePanel(f);
        table.SetShownClass("RetroGame");
        f.ui.Settle();
        int column = -1;
        for (int i = 0; i < table.Model().ColumnCount(); ++i)
            if (table.Model().PropertyAt(i) != nullptr && table.Model().PropertyAt(i)->Name() == "Publisher")
                column = i;
        REQUIRE(column >= 0);
        int row = -1;
        for (int i = 0; i < table.Model().RowCount(); ++i)
            if (table.Model().CellText(i, 0) == "Zeta Quest")
                row = i;
        REQUIRE(row >= 0);
        const std::size_t before = f.UndoCount();
        REQUIRE(table.BeginCellEdit(row, column));
        auto* editor = dynamic_cast<GDERowWidget*>(table.CellEditor());
        REQUIRE(editor != nullptr);
        CHECK(editor->Binder().Set("Publisher", Value::From(std::string("Home Press"))));
        table.EndCellEdit();
        f.ui.Settle();
        CHECK(f.UndoCount() == before + 1);
        CHECK(f.Game("Zeta Quest").Publisher() == "Home Press");
        CHECK(OriginOf(f.Game("Zeta Quest"), "Publisher") == MetadataOrigin::User);
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(f.Game("Zeta Quest").Publisher().empty());
        CHECK_FALSE(OriginOf(f.Game("Zeta Quest"), "Publisher").has_value());
    }

    TEST_CASE("the settings of the scrape appear in the property panel with their groups and tooltips")
    {
        MetaUi f("UiMetaSettings");
        f.Open();
        f.ui.editor->Selection().Set({f.data.config});
        f.ui.Settle();
        for (const char* name : {"MetadataSource", "ScrapeGameNames", "MetadataLanguages"})
        {
            const GDEBoundProperty* bound = f.ui.panel->Binder().FindBound(name);
            REQUIRE_MESSAGE(bound != nullptr, "no property " << name);
            CHECK(bound->property->Group() == "Metadata");
            CHECK(bound->property->ToolTip().size() > 40);
        }
        CHECK(f.ui.panel->Binder().FindBound("MetadataSource")->property->ToolTip().find("Any is ScreenScraper first") != std::string::npos);
        f.ui.editor->Selection().Set({f.data.systemConfig});
        f.ui.Settle();
        const GDEBoundProperty* override = f.ui.panel->Binder().FindBound("MetadataSource");
        REQUIRE(override != nullptr);
        CHECK(override->property->ToolTip().find("Any means the project's choice") != std::string::npos);
    }
}
