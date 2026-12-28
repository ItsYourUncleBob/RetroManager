#pragma once

// A real editor on a made-up scrape project for the Media panel and Alternatives dialog tests: two games (Mystic Quest, Zeta Quest) of snes and two
// slots (Box, Logo). The fake HTTP client and the made-up cache are those of UiScrapeFixture; nothing reaches the network or the Windows Credential
// Manager. Include after <doctest/doctest.h>.

#include <filesystem>
#include <fstream>
#include <string>

#include "Data/Scraper/ScraperGameMedia.h"
#include "Docking/GDEDockLayout.h"
#include "Menus/GDEMenuModel.h"
#include "Support/TestPng.h"
#include "UiScrapeFixture.h"
#include "Views/RetroAlternativesDialog.h"
#include "Views/RetroMediaPanel.h"
#include "Widgets/GDEGridView.h"

namespace RetroManagerTests
{

struct UiMediaFixture
{
    UiScrapeFixture f;
    static constexpr const char* MysticPath = "Games/Systems/snes/Mystic Quest";

    explicit UiMediaFixture(const std::string& name, bool open = true) : f(name)
    {
        f.data.AddGame("Mystic Quest");
        f.data.AddGame("Zeta Quest");
        f.data.AddSlot("Box", RetroManager::GameImageMediaType::BoxFront, RetroManager::ImageSource::LaunchBoxFirst);
        f.data.AddSlot("Logo", RetroManager::GameImageMediaType::ClearLogo, RetroManager::ImageSource::LaunchBoxFirst);
        if (open)
            f.Open();
    }

    RetroManager::RetroMediaPanel& Panel() { return f.extensions->MediaPanel(); }

    // Selects Mystic Quest and scrapes it (the command that waits for the run).
    void ScrapeMystic()
    {
        f.ui.Select(MysticPath);
        const std::size_t runs = f.Scrape().RunCount();
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(runs + 1));
    }

    // The item of the cell with this label, or -1.
    int ItemOf(const std::string& label)
    {
        const RetroManager::RetroMediaCellModel& model = Panel().Model();
        for (int i = 0; i < model.ItemCount(); ++i)
            if (model.CellAt(i)->label == label)
                return i;
        return -1;
    }

    // A made-up PNG outside the project and the cache.
    std::filesystem::path MakePng(const std::string& name, int width = 20, int height = 10)
    {
        const std::filesystem::path file = f.ui.folder.Path() / "Local" / name;
        std::filesystem::create_directories(file.parent_path());
        const std::vector<std::byte> bytes = TestPng::Build(width, height);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return file;
    }

    // The scraped node of Mystic Quest of the slot with this config name.
    RetroManager::ScraperGameMedia* NodeOf(const std::string& label)
    {
        const int item = ItemOf(label);
        if (item < 0)
            return nullptr;
        const RetroManager::MediaCell* cell = Panel().Model().CellAt(item);
        return dynamic_cast<RetroManager::ScraperGameMedia*>(f.ui.document->Find(cell->nodeId));
    }

    std::size_t UndoCount() { return f.ui.editor->Stack().Count(); }

    // The cache as it is on disk now.
    RetroManager::MediaCacheStore Cache()
    {
        RetroManager::MediaCacheStore cache(f.data.cacheRoot);
        REQUIRE(cache.Load().has_value());
        return cache;
    }

    // Shows the Media tab and lays the main window out, so that its cells have places.
    void ShowPanel()
    {
        f.ui.editor->ShowPanel(RetroManager::RetroMediaPanel::PanelId, false);
        f.ui.editor->MainWindow().LayoutNow();
        f.ui.editor->Application().ProcessPending();
        f.ui.editor->MainWindow().LayoutNow();
    }

    // The window position of the middle of a cell.
    GenericData::GDEPoint CellCenter(int item)
    {
        GenericData::GDEGridView* grid = Panel().Grid();
        const GenericData::GDERect rect = grid->ItemRect(item);
        return grid->MapToWindow({rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f});
    }
};

} // namespace RetroManagerTests
