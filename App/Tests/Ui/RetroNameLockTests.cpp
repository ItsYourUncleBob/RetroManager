// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "Application/GDEEditorApplication.h"
#include "Data/Games/RetroGame.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "GDAddChildCommand.h"
#include "GDRegistry.h"
#include "Tree/GDEProjectTree.h"
#include "UiMediaFixture.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

TEST_SUITE("RetroNameLock tree")
{
    TEST_CASE("The tree refuses a user rename of scraped nodes and still renames a game")
    {
        UiMediaFixture m("UiNameLock");
        m.ScrapeMystic();
        ScraperGameMedia* box = m.NodeOf("Box");
        REQUIRE(box != nullptr);
        auto* scrapedGame = dynamic_cast<ScraperGame*>(box->Owner());
        REQUIRE(scrapedGame != nullptr);
        auto* scrapedSystem = dynamic_cast<ScraperSystem*>(scrapedGame->Owner());
        REQUIRE(scrapedSystem != nullptr);

        // A medium of the system, added the way code does (a command), so that all four kinds are in the tree.
        auto systemMedium = GDRegistry::Instance().Create<ScraperSystemMedia>(CreateMode::New);
        systemMedium->SetName("Logo");
        ScraperSystemMedia* systemMediumPtr = systemMedium.get();
        auto add = GDAddChildCommand::Create(*scrapedSystem, std::move(systemMedium));
        REQUIRE(add.has_value());
        m.f.ui.editor->Stack().Execute(std::move(*add));
        m.f.ui.Settle();

        auto* tree = dynamic_cast<GDEProjectTree*>(m.f.ui.editor->PanelContent(GDEEditorApplication::ProjectTreePanelId));
        REQUIRE(tree != nullptr);
        GDEProjectTreeModel& model = tree->Model();
        const std::size_t steps = m.UndoCount();

        for (GDItem* item : {static_cast<GDItem*>(scrapedGame), static_cast<GDItem*>(box), static_cast<GDItem*>(scrapedSystem),
                             static_cast<GDItem*>(systemMediumPtr)})
        {
            INFO("node " << item->Class().Name() << " " << item->Name());
            const GDETreeNodeId node = model.NodeFor(item);
            REQUIRE(node != 0);
            const std::string before = item->Name();
            CHECK_FALSE(model.IsNodeEditable(node));
            CHECK_FALSE(model.SetNodeText(node, "Renamed by the user"));
            CHECK(item->Name() == before);
            m.f.ui.editor->Selection().Set({item});
            m.f.ui.Settle();
            CHECK_FALSE(tree->CanRename());
        }
        CHECK(m.UndoCount() == steps);

        // A game of the project is renamed as before.
        auto* game = dynamic_cast<RetroGame*>(&m.f.ui.Find(UiMediaFixture::MysticPath));
        REQUIRE(game != nullptr);
        const GDETreeNodeId gameNode = model.NodeFor(game);
        REQUIRE(gameNode != 0);
        CHECK(model.IsNodeEditable(gameNode));
        CHECK(model.SetNodeText(gameNode, "Mystic Quest Renamed"));
        CHECK(game->Name() == "Mystic Quest Renamed");
        m.f.ui.editor->Selection().Set({game});
        m.f.ui.Settle();
        CHECK(tree->CanRename());
    }
}
