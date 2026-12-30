// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <memory>
#include <optional>
#include <string>

#include "Binding/GDESelectionBinder.h"
#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "GDSetPropertyCommand.h"
#include "Panels/GDETablePanel.h"
#include "Properties/GDEBoolRow.h"
#include "Properties/GDEPointerRow.h"
#include "Properties/GDEResetButton.h"
#include "ReferenceTypeHandler.h"
#include "Scraper/Metadata/MetadataUserOrigins.h"
#include "UiMediaFixture.h"
#include "Views/RetroMediaCellModel.h"
#include "Widgets/GDETableView.h"

using namespace GenericData;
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

// The made-up scrape project with Mystic Quest scraped (Box has several LaunchBox candidates, Logo one).
struct ReadOnlyUi
{
    explicit ReadOnlyUi(const std::string& name) : m(name) { m.ScrapeMystic(); }

    void Select(GDObject& object)
    {
        m.f.ui.editor->Selection().Set({&object});
        m.f.ui.Settle();
    }

    UiMediaFixture m;
};

} // namespace

TEST_SUITE("RetroReadOnly rows")
{
    TEST_CASE("HasAlternatives and the other markers of a scraped media node are read-only rows that refuse a change")
    {
        ReadOnlyUi u("UiReadOnlyMedia");
        ScraperGameMedia* box = u.m.NodeOf("Box");
        REQUIRE(box != nullptr);
        u.Select(*box);
        GDESelectionBinder& binder = u.m.f.ui.panel->Binder();
        const std::size_t steps = u.m.UndoCount();
        for (const char* name : {"HasAlternatives", "MediaType", "SourceUrl", "Crc", "Region", "FileSize", "Source", "ConfigRef"})
        {
            INFO("property " << name);
            GDERowWidget& row = u.m.f.ui.RowOf(name);
            CHECK(row.IsReadOnly());
            CHECK_FALSE(row.Controls()->IsEnabled());
            CHECK_FALSE(row.ResetButton()->IsEnabled());
        }
        // Properties the user may still edit are editable.
        CHECK_FALSE(u.m.f.ui.RowOf("Locked").IsReadOnly());
        CHECK_FALSE(u.m.f.ui.RowOf("StorageLocation").IsReadOnly());

        // The bool row of HasAlternatives, and a refused change through the binder.
        CHECK(dynamic_cast<GDEBoolRow*>(u.m.f.ui.panel->FindRow("HasAlternatives")) != nullptr);
        const bool before = box->HasAlternatives();
        CHECK_FALSE(binder.Set("HasAlternatives", Value::From(!before)));
        CHECK_FALSE(binder.Set("Crc", Value::From(std::string("00000000"))));
        CHECK(box->HasAlternatives() == before);
        CHECK(u.m.UndoCount() == steps);

        // Code writes it all the same, through a command (one undo step).
        auto set = GDSetPropertyCommand::Create(*box, "HasAlternatives", Value::From(!before));
        REQUIRE(set.has_value());
        u.m.f.ui.editor->Stack().Execute(std::move(*set));
        CHECK(box->HasAlternatives() == !before);
        CHECK(u.m.UndoCount() == steps + 1);
    }

    TEST_CASE("A reference property (ScraperGame.Game) is a read-only pointer row that refuses a change")
    {
        ReadOnlyUi u("UiReadOnlyReference");
        ScraperGameMedia* box = u.m.NodeOf("Box");
        REQUIRE(box != nullptr);
        auto* scrapedGame = dynamic_cast<ScraperGame*>(box->Owner());
        REQUIRE(scrapedGame != nullptr);
        u.Select(*scrapedGame);
        GDEPointerRow& row = u.m.f.ui.RowOf<GDEPointerRow>("Game");
        CHECK(row.IsReadOnly());
        CHECK_FALSE(row.Controls()->IsEnabled());
        const std::size_t steps = u.m.UndoCount();
        GDObject& zeta = u.m.f.ui.Find("Games/Systems/snes/Zeta Quest");
        const DDProperty* property = scrapedGame->Class().FindProperty("Game");
        REQUIRE(property != nullptr);
        const ObjectRef before = scrapedGame->GameRef();
        CHECK_FALSE(u.m.f.ui.panel->Binder().Set("Game", Value(*property->Handler(), ObjectRef {zeta.Id(), &zeta})));
        CHECK(scrapedGame->GameRef() == before);
        CHECK(u.m.UndoCount() == steps);
        // Code may.
        REQUIRE(scrapedGame->SetProperty("Game", Value(*property->Handler(), ObjectRef {zeta.Id(), &zeta})).has_value());
        CHECK(scrapedGame->GameRef().id == zeta.Id());
    }

    TEST_CASE("The Table panel refuses to edit a cell of a read-only property")
    {
        ReadOnlyUi u("UiReadOnlyTable");
        ScraperGameMedia* box = u.m.NodeOf("Box");
        REQUIRE(box != nullptr);
        auto* scrapedGame = dynamic_cast<ScraperGame*>(box->Owner());
        REQUIRE(scrapedGame != nullptr);
        GDEEditorApplication& editor = *u.m.f.ui.editor;
        GDEWindowOptions options;
        options.title = "Table test";
        options.size = {900.0f, 300.0f};
        options.createRenderer = false;
        GDEWindow* window = editor.Application().AddWindow(std::make_unique<GDEWindow>(options));
        auto owner = std::make_unique<GDETablePanel>(editor.Documents(), editor.Selection(), editor.Stack(), *editor.Options().description);
        GDETablePanel* table = owner.get();
        window->SetRoot(std::move(owner));
        editor.Selection().Set({scrapedGame});
        editor.Application().ProcessPending();
        window->LayoutNow();
        REQUIRE(table->Model().RowCount() >= 1);
        int hasAlternatives = -1;
        int locked = -1;
        for (int i = 0; i < table->Model().ColumnCount(); ++i)
        {
            if (table->Model().Column(i).title == "HasAlternatives")
                hasAlternatives = i;
            if (table->Model().Column(i).title == "Locked")
                locked = i;
        }
        REQUIRE(hasAlternatives >= 0);
        REQUIRE(locked >= 0);
        const std::size_t steps = u.m.UndoCount();
        CHECK_FALSE(table->Model().IsCellEditable(0, hasAlternatives));
        CHECK_FALSE(table->BeginCellEdit(0, hasAlternatives));
        CHECK(table->CellEditor() == nullptr);
        CHECK(table->BeginCellEdit(0, locked)); // an editable cell of the same row opens
        table->EndCellEdit();
        CHECK(u.m.UndoCount() == steps);
        editor.Application().DeleteLater(window);
        editor.Application().ProcessPending();
    }

    TEST_CASE("A text field of a game stays editable and an edit through the panel marks it as the user's")
    {
        ReadOnlyUi u("UiReadOnlyText");
        u.m.f.ui.Select(UiMediaFixture::MysticPath);
        GDERowWidget& row = u.m.f.ui.RowOf("Description");
        CHECK_FALSE(row.IsReadOnly());
        CHECK(row.Controls()->IsEnabled());
        const std::size_t steps = u.m.UndoCount();
        REQUIRE(u.m.f.ui.panel->Binder().Set("Description", Value::From(std::string("My own words"))));
        auto* game = dynamic_cast<RetroGame*>(&u.m.f.ui.Find(UiMediaFixture::MysticPath));
        REQUIRE(game != nullptr);
        CHECK(game->Description() == "My own words");
        CHECK(OriginOf(*game, "Description") == MetadataOrigin::User);
        CHECK(u.m.UndoCount() == steps + 1);
    }

    TEST_CASE("The icon of a cell and the node's HasAlternatives agree after a scrape: on for the Box, off for the Logo")
    {
        ReadOnlyUi u("UiReadOnlyAgree");
        u.m.ShowPanel();
        u.m.f.ui.Select(UiMediaFixture::MysticPath);
        const int box = u.m.ItemOf("Box");
        const int logo = u.m.ItemOf("Logo");
        REQUIRE(box >= 0);
        REQUIRE(logo >= 0);
        ScraperGameMedia* boxNode = u.m.NodeOf("Box");
        ScraperGameMedia* logoNode = u.m.NodeOf("Logo");
        REQUIRE(boxNode != nullptr);
        REQUIRE(logoNode != nullptr);
        CHECK(u.m.Panel().Model().Look(box).alternatives);
        CHECK(boxNode->HasAlternatives());
        CHECK_FALSE(u.m.Panel().Model().Look(logo).alternatives);
        CHECK_FALSE(logoNode->HasAlternatives());
        // The property panel shows the stored value as a read-only row.
        u.Select(*boxNode);
        CHECK(u.m.f.ui.RowOf<GDEBoolRow>("HasAlternatives").IsReadOnly());
    }
}
