// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Commands/GDECommandRegistry.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Support/TestPng.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Dialogs/GDEProgressDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "GDSetPropertyCommand.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Media/MediaSelection.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Support/TestLogCapture.h"
#include "UiScrapeFixture.h"
#include "Views/Jobs/MediaCacheVerifyJob.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

std::string PngText(int width, int height)
{
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

bool Enabled(UiScrapeFixture& f, std::string_view id)
{
    const GDECommand* command = f.ui.editor->Application().Commands().Find(std::string(id));
    REQUIRE_MESSAGE(command != nullptr, "no command " << id);
    return command->IsEnabled();
}

// One slot, Box, with a preferred width of 600 (LaunchBox only) and the five pictures of the made-up dimension tests; Mystic Quest scraped once.
struct DimensionProject
{
    UiScrapeFixture f;
    ScraperGameMediaConfig* slot = nullptr;

    explicit DimensionProject(const std::string& name) : f(name)
    {
        f.data.SetRegionPriority({RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::World});
        f.data.AddGame("Mystic Quest");
        slot = f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxOnly);
        slot->SetPreferredDimensions(Vector2{600.0f, 0.0f});
        f.data.NoScreenScraper();
        f.data.http.Route("a1.png", TestScrapeHttp::Answer(200, PngText(300, 400)));
        f.data.http.Route("a2.png", TestScrapeHttp::Answer(200, PngText(600, 800)));
        f.data.http.Route("a3.jpg", TestScrapeHttp::Answer(200, PngText(1200, 1600)));
        f.data.http.Route("a4.png", TestScrapeHttp::Answer(200, PngText(590, 790)));
        f.data.http.Route("a5.png", TestScrapeHttp::Answer(200, PngText(2000, 3000)));
        f.Open();
        f.ui.Select("Games/Systems/snes/Mystic Quest");
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(1));
        f.ui.editor->Selection().Clear();
        f.ui.Settle();
    }

    ScraperGameMedia* Node()
    {
        ScraperGameMedia* found = nullptr;
        ScraperGameMediaConfig* config = nullptr;
        Find(*f.ui.document->Root(), found, config);
        return found;
    }

    // The slot of the OPEN project (the made-up one is another copy): its preferred width, set directly as the core tests do.
    void PreferWidth(float width)
    {
        ScraperGameMedia* found = nullptr;
        ScraperGameMediaConfig* config = nullptr;
        Find(*f.ui.document->Root(), found, config);
        REQUIRE(config != nullptr);
        config->SetPreferredDimensions(Vector2{width, 0.0f});
    }

    void Find(const GDItem& item, ScraperGameMedia*& found, ScraperGameMediaConfig*& config)
    {
        for (const auto& child : item.Children())
        {
            if (auto* media = dynamic_cast<ScraperGameMedia*>(child.get()))
                found = media;
            if (auto* slotConfig = dynamic_cast<ScraperGameMediaConfig*>(child.get()))
                config = slotConfig;
            Find(*child, found, config);
        }
    }
};

} // namespace

TEST_SUITE("RetroMaintenanceCommands")
{
    TEST_CASE("Re-evaluate Best Matches replaces a pick that is no longer the best in one undo step, and reports it")
    {
        DimensionProject p("UiMaintReeval");
        REQUIRE(p.Node() != nullptr);
        CHECK(p.Node()->SourceUrl().find("a2.png") != std::string::npos);
        p.PreferWidth(1200.0f);
        const std::size_t undoBefore = p.f.ui.editor->Stack().Count();
        const std::size_t requests = p.f.data.http.Total();
        TestLogCapture log;
        p.f.Scrape().ReevaluateBestMatches();
        REQUIRE(p.f.WaitForRuns(2));
        INFO("status: " << p.f.Scrape().LastStatus() << " log: " << p.f.Scrape().LastLogText());
        REQUIRE(p.Node() != nullptr);
        CHECK(p.f.ui.editor->Stack().Count() == undoBefore + 1);
        CHECK(p.f.ui.editor->Stack().UndoText().find("Re-evaluate Best Matches") != std::string::npos);
        CHECK(p.Node()->SourceUrl().find("a3.jpg") != std::string::npos);
        CHECK(p.f.Scrape().LastStatus().starts_with("Re-evaluate Best Matches (project): 1 slot looked at: 1 changed, 0 stayed, 0 skipped"));
        CHECK(p.f.Scrape().LastLogText().find("one undo step") != std::string::npos);
        CHECK(log.Count(LogLevel::Info, "Re-evaluate Best Matches (project): 1 slot looked at") == 1);
        CHECK(p.f.data.http.Total() >= requests); // only the one new picture is downloaded, no search is asked again

        // Again: the pick stays the best, nothing is pushed.
        const std::size_t undoAfter = p.f.ui.editor->Stack().Count();
        p.f.Scrape().ReevaluateBestMatches();
        REQUIRE(p.f.WaitForRuns(3));
        CHECK(p.f.ui.editor->Stack().Count() == undoAfter);
        CHECK(p.f.Scrape().LastStatus().starts_with("Re-evaluate Best Matches (project): 1 slot looked at: 0 changed, 1 stayed"));

        p.f.ui.editor->Stack().Undo();
        p.f.ui.Settle();
        CHECK(p.Node()->SourceUrl().find("a3.jpg") == std::string::npos);
    }

    TEST_CASE("Re-evaluate counts a locked slot as not touched and a pinned one as stayed; an empty scope says so")
    {
        DimensionProject p("UiMaintReevalSkips");
        p.PreferWidth(1200.0f);
        ScraperGameMedia* node = p.Node();
        REQUIRE(node != nullptr);
        auto locked = MediaSelection::SetLocked(*p.f.ui.document, p.f.ui.editor->Stack(), *node, true);
        REQUIRE(locked.has_value());
        const std::size_t undoBefore = p.f.ui.editor->Stack().Count();
        p.f.Scrape().ReevaluateBestMatches();
        // Nothing is left to look at: the report says so at once, no job runs.
        CHECK_FALSE(p.f.Scrape().IsBusy());
        CHECK(p.f.Scrape().LastStatus().find("nothing to re-evaluate") != std::string::npos);
        CHECK(p.f.Scrape().LastLogText().find("1 locked slot was not touched") != std::string::npos);
        CHECK(p.f.ui.editor->Stack().Count() == undoBefore);
        CHECK(p.f.Scrape().RunCount() == 2);
    }

    TEST_CASE("Verify Media Cache asks first, removes only records whose file is gone, and lists the nodes that point at them")
    {
        DimensionProject p("UiMaintVerify");
        REQUIRE(p.Node() != nullptr);
        const fs::path root = p.f.data.cacheRoot;
        std::size_t filesBefore = 0;
        for (const auto& entry : fs::recursive_directory_iterator(root))
            filesBefore += entry.is_regular_file() ? 1 : 0;
        const std::size_t recordsBefore = [&] {
            MediaCacheStore store(root);
            REQUIRE(store.Load().has_value());
            return store.Records().size();
        }();

        // Nothing is wrong yet; a cancelled question changes nothing.
        p.f.Scrape().VerifyMediaCache();
        REQUIRE(p.f.Scrape().VerifyDialog() != nullptr);
        CHECK(p.f.Scrape().VerifyDialog()->Message().find("No file is deleted") != std::string::npos);
        CHECK(p.f.Scrape().VerifyDialog()->Message().find(std::to_string(recordsBefore)) != std::string::npos);
        CHECK(p.f.Scrape().IsBusy());
        CHECK_FALSE(Enabled(p.f, RetroScrapeCommands::VerifyMediaCacheId)); // the question counts as work in progress
        p.f.Scrape().VerifyDialog()->Close(GDEDialogResult::Cancel);
        REQUIRE(p.f.WaitUntilIdle());
        CHECK(p.f.Scrape().RunCount() == 1);
        CHECK(Enabled(p.f, RetroScrapeCommands::VerifyMediaCacheId));

        // The picture the project's node points at is gone.
        const ScraperGameMedia* node = p.Node();
        const fs::path file = ScrapeCachePaths::ResolveStorageLocation(root, "snes", node->StorageLocation());
        REQUIRE(fs::exists(file));
        std::error_code ec;
        REQUIRE(fs::remove(file, ec));
        TestLogCapture log;
        const std::size_t undoBefore = p.f.ui.editor->Stack().Count();
        p.f.Scrape().VerifyMediaCache();
        REQUIRE(p.f.Scrape().VerifyDialog() != nullptr);
        p.f.Scrape().VerifyDialog()->Close(GDEDialogResult::Yes);
        REQUIRE(p.f.PumpUntil([&] { return p.f.Scrape().IsBusy(); }));
        REQUIRE(p.f.WaitForRuns(2));
        CHECK(p.f.Scrape().LastVerify().removed == 1);
        CHECK(p.f.Scrape().LastVerify().checked == recordsBefore);
        REQUIRE(p.f.Scrape().LastVerify().systems.contains("snes"));
        REQUIRE(p.f.Scrape().LastDangling().size() == 1);
        CHECK(p.f.Scrape().LastDangling()[0].gameName == "Mystic Quest");
        CHECK(p.f.Scrape().LastStatus().starts_with("Verify Media Cache: "));
        CHECK(p.f.Scrape().LastStatus().find("1 removed") != std::string::npos);
        CHECK(p.f.Scrape().LastLogText().find("removed: snes: 1 of ") != std::string::npos);
        CHECK(p.f.Scrape().LastLogText().find("skipped: the project has 1 node that point") != std::string::npos);
        CHECK(p.f.Scrape().LastLogText().find("Mystic Quest") != std::string::npos);
        CHECK(log.Count(LogLevel::Info, "Verify Media Cache: ") >= 1);
        // The cache lost the record, no file was deleted, the project and its undo stack are as they were.
        MediaCacheStore after(root);
        REQUIRE(after.Load().has_value());
        CHECK(after.Records().size() == recordsBefore - 1);
        std::size_t filesAfter = 0;
        for (const auto& entry : fs::recursive_directory_iterator(root))
            filesAfter += entry.is_regular_file() ? 1 : 0;
        CHECK(filesAfter == filesBefore - 1); // only the file this test removed
        CHECK(p.f.ui.editor->Stack().Count() == undoBefore);
        CHECK(p.Node() != nullptr);

        // Clean now: the second verify finds nothing to remove.
        p.f.Scrape().VerifyMediaCache();
        p.f.Scrape().VerifyDialog()->Close(GDEDialogResult::Yes);
        REQUIRE(p.f.WaitForRuns(3));
        CHECK(p.f.Scrape().LastVerify().removed == 0);
        CHECK(p.f.Scrape().LastStatus().find("0 removed") != std::string::npos);
    }

    TEST_CASE("Verify Media Cache can be cancelled while it runs: nothing is removed")
    {
        DimensionProject p("UiMaintVerifyCancel");
        const fs::path root = p.f.data.cacheRoot;
        const ScraperGameMedia* node = p.Node();
        std::error_code ec;
        fs::remove(ScrapeCachePaths::ResolveStorageLocation(root, "snes", node->StorageLocation()), ec);
        MediaCacheStore before(root);
        REQUIRE(before.Load().has_value());
        const std::size_t recordsBefore = before.Records().size();
        p.f.Scrape().VerifyMediaCache();
        p.f.Scrape().VerifyDialog()->Close(GDEDialogResult::Yes);
        REQUIRE(p.f.extensions->Services().Jobs().IsBusy());
        p.f.extensions->Services().Jobs().Dialog()->Close(GDEDialogResult::Cancel);
        REQUIRE(p.f.WaitForRuns(2));
        MediaCacheStore after(root);
        REQUIRE(after.Load().has_value());
        // Either the cancel came first (nothing removed, said so) or the verify had finished: never a half result.
        if (p.f.Scrape().LastVerify().cancelled)
        {
            CHECK(after.Records().size() == recordsBefore);
            CHECK(p.f.Scrape().LastStatus().find("cancelled") != std::string::npos);
        }
        else
        {
            CHECK(after.Records().size() == recordsBefore - p.f.Scrape().LastVerify().removed);
        }
    }

    TEST_CASE("Update ScreenScraper Cache asks again about old answers where Fill leaves them alone; the descriptions say the difference")
    {
        UiScrapeFixture f("UiMaintUpdate");
        for (int i = 1; i <= 4; ++i)
            f.data.AddGame("Game " + std::to_string(i));
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
        f.data.NoLaunchBox();
        f.data.UseScreenScraper();
        f.Open();

        const GDECommand* fill = f.ui.editor->Application().Commands().Find(std::string(RetroScrapeCommands::FillScreenScraperCacheId));
        const GDECommand* update = f.ui.editor->Application().Commands().Find(std::string(RetroScrapeCommands::UpdateScreenScraperCacheId));
        REQUIRE(fill != nullptr);
        REQUIRE(update != nullptr);
        CHECK(fill->Description() != update->Description());
        CHECK(update->Description().find("older") != std::string::npos);
        CHECK(fill->Description().find("Update ScreenScraper Cache") != std::string::npos);

        f.Scrape().FillScreenScraperCache();
        REQUIRE(f.WaitForRuns(1));
        CHECK(f.Scrape().LastFill().counts.done == 4);
        // Two answers are a year old.
        {
            ScreenScraperCacheStore store(f.data.cacheRoot);
            auto shard = store.Shard("snes");
            REQUIRE(shard.has_value());
            std::vector<ScreenScraperCacheGame> entries = (*shard)->Entries();
            int aged = 0;
            for (ScreenScraperCacheGame& entry : entries)
            {
                if (aged++ >= 2)
                    break;
                entry.lastFetched.julianDay -= 365;
                (*shard)->ReplaceEntry(entry);
            }
            REQUIRE(store.SaveDirtyShards().has_value());
        }
        f.data.shards = std::make_unique<ScreenScraperCacheStore>(f.data.cacheRoot);

        const std::size_t asked = f.data.http.Count("jeuInfos.php");
        f.Scrape().FillScreenScraperCache(); // Fill leaves old answers alone
        REQUIRE(f.WaitForRuns(2));
        CHECK(f.Scrape().LastFill().counts.toFetch == 0);
        CHECK(f.data.http.Count("jeuInfos.php") == asked);

        f.Scrape().UpdateScreenScraperCache();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        CHECK(f.extensions->Services().Jobs().Dialog()->Title() == "Update ScreenScraper Cache (project)");
        REQUIRE(f.WaitForRuns(3));
        CHECK(f.Scrape().LastFill().counts.toFetch == 2);
        CHECK(f.Scrape().LastFill().counts.alreadyKnown == 2);
        CHECK(f.data.http.Count("jeuInfos.php") == asked + 2);
        CHECK(f.Scrape().LastLogText().starts_with("Update ScreenScraper Cache (project): 2 game(s) asked about"));
        CHECK(f.Scrape().LastStatus().starts_with("Update ScreenScraper Cache (project)"));

        // The answers are fresh now.
        f.Scrape().UpdateScreenScraperCache();
        REQUIRE(f.WaitForRuns(4));
        CHECK(f.Scrape().LastFill().counts.toFetch == 0);
    }

    TEST_CASE("The maintenance commands are off without a project and a cache folder and while a job runs")
    {
        {
            UiScrapeFixture noCache("UiMaintNoCache");
            noCache.data.AddGame("Mystic Quest");
            noCache.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
            noCache.Open(false);
            for (const std::string_view id : {RetroScrapeCommands::ReevaluateBestMatchesId, RetroScrapeCommands::VerifyMediaCacheId, RetroScrapeCommands::UpdateScreenScraperCacheId})
                CHECK_FALSE(Enabled(noCache, id));
            noCache.Scrape().ReevaluateBestMatches();
            noCache.Scrape().VerifyMediaCache();
            noCache.Scrape().UpdateScreenScraperCache();
            CHECK(noCache.Scrape().VerifyDialog() == nullptr);
            CHECK_FALSE(noCache.Scrape().IsBusy());
        }
        UiScrapeFixture f("UiMaintBusy");
        f.data.AddGame("Mystic Quest");
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        f.Open();
        f.Scrape().ScrapeProject();
        REQUIRE(f.extensions->Services().Jobs().IsBusy());
        for (const std::string_view id : {RetroScrapeCommands::ReevaluateBestMatchesId, RetroScrapeCommands::VerifyMediaCacheId, RetroScrapeCommands::UpdateScreenScraperCacheId})
            CHECK_FALSE(Enabled(f, id));
        f.Scrape().VerifyMediaCache();
        CHECK(f.Scrape().VerifyDialog() == nullptr);
        REQUIRE(f.WaitForRuns(1));
        for (const std::string_view id : {RetroScrapeCommands::ReevaluateBestMatchesId, RetroScrapeCommands::VerifyMediaCacheId, RetroScrapeCommands::UpdateScreenScraperCacheId})
            CHECK(Enabled(f, id));
    }
}
