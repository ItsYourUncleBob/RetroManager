// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "Curation/ListFilterRunner.h"
#include "Curation/ListFilterService.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroTreeColumns.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Support/TestImportProject.h"
#include "Support/TestMainThread.h"
#include "Support/TestValues.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

struct Fixture
{
    TestImportProject project;
    RetroSystem* snes = nullptr;
    std::filesystem::path listFile;

    explicit Fixture(const std::string& name) : project(name), listFile(project.Root() / "Lists" / "Snes.txt")
    {
        snes = project.AddSystem("snes");
    }

    RetroGame* Game(const std::string& name, bool included = true)
    {
        return project.AddGame(snes, name, "./" + name + ".sfc", included);
    }
    void List(const std::string& text) { TestImportProject::WriteText(listFile, text); }

    // `table`: the system table to use (default: the small one of the project helper, which has no LaunchBox platform names).
    ListFilterResult Run(bool useLaunchBox = false, const RetroSystemTable* table = nullptr)
    {
        ListFilterRequest request;
        request.system = snes->Id();
        request.listFile = listFile;
        return ListFilterService::Run(project.Document(), project.Stack(), request, table != nullptr ? *table : project.Table(), useLaunchBox);
    }

    GamesData& Games()
    {
        for (const auto& child : project.Document().Root()->Children())
        {
            if (auto* games = dynamic_cast<GamesData*>(child.get()))
                return *games;
        }
        FAIL("no GamesData");
        std::abort();
    }

    ScraperConfig& Config()
    {
        for (const auto& child : project.Document().Root()->Children())
        {
            if (dynamic_cast<ScraperData*>(child.get()) == nullptr)
                continue;
            for (const auto& item : child->Children())
            {
                if (auto* config = dynamic_cast<ScraperConfig*>(item.get()))
                    return *config;
            }
        }
        FAIL("no ScraperConfig");
        std::abort();
    }

    // IsIncluded and OurRanking of every game of the system, as text.
    std::string State()
    {
        std::string text;
        for (const auto& child : snes->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(child.get());
            text += game->Name() + (game->IsIncluded() ? " in " : " out ") + std::to_string(game->OurRanking()) + "; ";
        }
        return text;
    }
};

// The included games the tree shows for the Games item.
std::string Shown(const GamesData& games)
{
    return games.TreeCell(RetroTreeColumns::Games).text;
}

struct Watcher : SignalReceiver
{
    bool finished = false;
    int progressCount = 0;
    int applyingCount = 0;
    ListFilterRunner* cancelOnApply = nullptr;
    ListFilterResult result;
    void OnFinished(const ListFilterResult& value)
    {
        finished = true;
        result = value;
    }
    void OnProgress(const ImportProgress& progress)
    {
        ++progressCount;
        if (progress.phase == ImportProgress::Phase::Applying && progress.done > 0)
        {
            ++applyingCount;
            if (cancelOnApply != nullptr)
                cancelOnApply->Cancel();
        }
    }
};

} // namespace

TEST_CASE("Filter By List File includes the listed games, ranks them and excludes the rest")
{
    Fixture f("FilterBasic");
    f.Game("Alpha Quest (USA)");
    f.Game("Beta Quest");
    f.Game("Gamma Quest", false);
    f.Game("Delta Quest");
    f.List("# best first\r\nGamma Quest\r\nAlpha Quest\r\nMissing Quest\r\n");
    f.project.Save();
    const ListFilterResult result = f.Run();
    INFO(result.SummaryText());
    REQUIRE_FALSE(result.failed);
    CHECK(result.systemName == "snes");
    CHECK(result.listFileName == "Snes.txt");
    CHECK(result.gamesLooked == 4);
    CHECK(result.listEntries == 3);
    CHECK(result.included == 2);
    CHECK(result.excluded == 2);
    CHECK(result.matched == 2);
    CHECK(result.unmatched == std::vector<std::string>{"Missing Quest"});
    CHECK(result.gamesChanged == 4);
    CHECK(result.ChangedProject());
    CHECK(f.State() == "Alpha Quest (USA) in 1; Beta Quest out -1; Gamma Quest in 0; Delta Quest out -1; ");
    // The same listing as one line each in the log text.
    const std::string text = result.SummaryText();
    CHECK(text.find("2 of 4 games included") != std::string::npos);
    CHECK(text.find("not matched: Missing Quest") != std::string::npos);
    CHECK(f.project.Document().IsDirty());
}

TEST_CASE("Filter By List File is one undo step that restores IsIncluded and OurRanking of every game")
{
    Fixture f("FilterUndo");
    for (int i = 0; i < 40; ++i)
        f.Game("Quest Number " + std::to_string(i), i % 3 == 0);
    f.project.Save();
    const std::string before = f.State();
    f.List("Quest Number 5\nQuest Number 30\nQuest Number 7\n");
    const std::size_t commands = f.project.Stack().Count();
    const ListFilterResult result = f.Run();
    REQUIRE_FALSE(result.failed);
    const std::string after = f.State();
    CHECK(after != before);
    CHECK(result.included == 3);
    // One undo entry, whatever the number of games changed.
    CHECK(f.project.Stack().Count() == commands + 1);
    CHECK(f.project.Stack().UndoText().find("Filter By List File") != std::string::npos);
    f.project.Stack().Undo();
    CHECK(f.State() == before);
    CHECK_FALSE(f.project.Document().IsDirty());
    f.project.Stack().Redo();
    CHECK(f.State() == after);
}

TEST_CASE("Running the filter again with the same list plans and changes nothing")
{
    Fixture f("FilterRepeat");
    f.Game("Alpha Quest");
    f.Game("Beta Quest");
    f.Game("Gamma Quest");
    f.List("Beta Quest\nAlpha Quest\n");
    CHECK(f.Run().ChangedProject());
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();
    const ListFilterResult again = f.Run();
    REQUIRE_FALSE(again.failed);
    CHECK_FALSE(again.ChangedProject());
    CHECK(again.gamesChanged == 0);
    CHECK(again.included == 2);
    CHECK(f.project.Stack().Count() == commands);
    CHECK_FALSE(f.project.Document().IsDirty());
}

TEST_CASE("MaxGamesToKeep of the system limits the included games")
{
    Fixture f("FilterMax");
    for (const char* name : {"Alpha Quest", "Beta Quest", "Gamma Quest", "Delta Quest"})
        f.Game(name);
    f.snes->SetMaxGamesToKeep(2);
    f.List("Delta Quest\nGamma Quest\nBeta Quest\nAlpha Quest\n");
    const ListFilterResult result = f.Run();
    REQUIRE_FALSE(result.failed);
    CHECK(result.included == 2);
    CHECK(result.cutByLimit == 2);
    CHECK(result.maxGamesToKeep == 2);
    CHECK(f.State() == "Alpha Quest out 3; Beta Quest out 2; Gamma Quest in 1; Delta Quest in 0; ");
    CHECK(result.SummaryText().find("limit MaxGamesToKeep 2: 2 matched games cut") != std::string::npos);
}

TEST_CASE("The region priority of the project chooses between the ROMs of a title")
{
    Fixture f("FilterRegion");
    f.Game("Alpha Quest (Europe)");
    f.Game("Alpha Quest (USA)");
    f.Game("Alpha Quest (Japan)");
    TestValues::SetEnums(f.Config(), "RegionPriority", {"Europe", "NorthAmerica"});
    f.List("Alpha Quest\n");
    REQUIRE_FALSE(f.Run().failed);
    CHECK(f.State() == "Alpha Quest (Europe) in 0; Alpha Quest (USA) out -1; Alpha Quest (Japan) out -1; ");
}

TEST_CASE("A game identified from a DAT file is matched by its identified name")
{
    Fixture f("FilterIdentified");
    RetroGame* game = f.Game("rom_0001");
    game->SetIdentifiedName("Alpha Quest (USA) (Rev 1)");
    f.Game("Beta Quest");
    f.List("Alpha Quest\n");
    REQUIRE_FALSE(f.Run().failed);
    CHECK(f.State() == "rom_0001 in 0; Beta Quest out -1; ");
}

TEST_CASE("The included games shown in the tree follow the filter, its undo and its redo")
{
    Fixture f("FilterCounts");
    for (int i = 0; i < 12; ++i)
        f.Game("Quest Number " + std::to_string(i));
    GamesData& games = f.Games();
    CHECK(Shown(games) == "12");
    f.List("Quest Number 3\nQuest Number 4\nQuest Number 5\n");
    REQUIRE_FALSE(f.Run().failed);
    CHECK(Shown(games) == "3");
    CHECK(games.CountIncludedGames() == 3);
    f.project.Stack().Undo();
    CHECK(Shown(games) == "12");
    f.project.Stack().Redo();
    CHECK(Shown(games) == "3");
    f.snes->SetMaxGamesToKeep(1);
    REQUIRE_FALSE(f.Run().failed);
    CHECK(Shown(games) == "1");
    CHECK(games.CountIncludedGames() == 1);
}

TEST_CASE("Filter By List File fails cleanly: no list file, no such system")
{
    Fixture f("FilterFailures");
    f.Game("Alpha Quest");
    f.project.Save();
    const std::string before = f.State();
    const ListFilterResult noFile = f.Run();
    CHECK(noFile.failed);
    CHECK(noFile.error.find("cannot open the list file") != std::string::npos);
    CHECK(noFile.SummaryText().find("failed") != std::string::npos);
    CHECK(f.State() == before);
    CHECK_FALSE(f.project.Document().IsDirty());
    CHECK_FALSE(f.project.Stack().CanUndo());
    f.List("Alpha Quest\n");
    ListFilterRequest request;
    request.system = UniqueId(12345);
    request.listFile = f.listFile;
    const ListFilterResult noSystem = ListFilterService::Run(f.project.Document(), f.project.Stack(), request, f.project.Table(), false);
    CHECK(noSystem.failed);
    CHECK(noSystem.error.find("not in the project") != std::string::npos);
}

TEST_CASE("Cancelling before the apply leaves the project as it was")
{
    Fixture f("FilterCancelEarly");
    for (int i = 0; i < 30; ++i)
        f.Game("Quest Number " + std::to_string(i));
    f.List("Quest Number 1\nQuest Number 2\n");
    f.project.Save();
    const std::string before = f.State();
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    ListFilterRequest request;
    request.system = f.snes->Id();
    request.listFile = f.listFile;
    ListFilterRunner runner(pool, queue, f.project.Document(), f.project.Stack(), request, f.project.Table());
    runner.SetUseLaunchBox(false);
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.Start();
    runner.Cancel();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK(watcher.result.cancelled);
    CHECK_FALSE(watcher.result.failed);
    CHECK(f.State() == before);
    CHECK_FALSE(f.project.Document().IsDirty());
    CHECK_FALSE(f.project.Stack().CanUndo());
}

TEST_CASE("Cancelling in the middle of the apply undoes what was applied")
{
    Fixture f("FilterCancelApply");
    for (int i = 0; i < 300; ++i)
        f.Game("Quest Number " + std::to_string(i));
    std::string list;
    for (int i = 0; i < 300; i += 2)
        list += "Quest Number " + std::to_string(i) + "\n";
    f.List(list);
    f.project.Save();
    const std::string before = f.State();
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    ListFilterRequest request;
    request.system = f.snes->Id();
    request.listFile = f.listFile;
    ListFilterRunner runner(pool, queue, f.project.Document(), f.project.Stack(), request, f.project.Table());
    runner.SetUseLaunchBox(false);
    runner.SetSliceBudget(std::chrono::milliseconds(0));
    Watcher watcher;
    watcher.cancelOnApply = &runner;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.ProgressChanged.Connect(&watcher, &Watcher::OnProgress);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK(watcher.applyingCount >= 1);
    CHECK(watcher.result.cancelled);
    CHECK(f.State() == before);
    CHECK_FALSE(f.project.Document().IsDirty());
    CHECK_FALSE(f.project.Stack().CanUndo());
}

TEST_CASE("The apply runs in slices and reports its progress")
{
    Fixture f("FilterSlices");
    for (int i = 0; i < 200; ++i)
        f.Game("Quest Number " + std::to_string(i));
    f.List("Quest Number 1\nQuest Number 2\n");
    GDMainThreadQueue queue;
    GDWorkerPool pool(queue);
    ListFilterRequest request;
    request.system = f.snes->Id();
    request.listFile = f.listFile;
    ListFilterRunner runner(pool, queue, f.project.Document(), f.project.Stack(), request, f.project.Table());
    runner.SetUseLaunchBox(false);
    runner.SetSliceBudget(std::chrono::milliseconds(0));
    Watcher watcher;
    runner.Finished.Connect(&watcher, &Watcher::OnFinished);
    runner.ProgressChanged.Connect(&watcher, &Watcher::OnProgress);
    runner.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CHECK_FALSE(watcher.result.failed);
    // 198 games lose their inclusion and 2 get a rank: 200 changes, a progress report for each.
    CHECK(watcher.result.gamesChanged == 200);
    CHECK(watcher.applyingCount >= 100);
    CHECK(f.project.Stack().Count() == 1);
}

TEST_CASE("LaunchBox data of the project's scrape cache folder is used when it is there")
{
    Fixture f("FilterLaunchBox");
    const std::filesystem::path cache = f.project.Root() / "ScrapeCache";
    TestImportProject::WriteText(cache / "LaunchBox" / "Metadata.xml",
                                 "<LaunchBox>\n"
                                 "<Game><Name>Dark Journey</Name><DatabaseID>1</DatabaseID><Platform>Super Nintendo Entertainment System</Platform></Game>\n"
                                 "<GameAlternateName><AlternateName>Mystery Voyage</AlternateName><DatabaseID>1</DatabaseID></GameAlternateName>\n"
                                 "</LaunchBox>\n");
    dynamic_cast<RetroProject*>(f.project.Document().Root())->SetScrapeCacheRoot("ScrapeCache");
    f.Game("Mystery Voyage (USA)");
    f.Game("Other Quest");
    f.List("Dark Journey\n");
    f.project.Save();
    const std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(table.has_value());
    // By title only, nothing matches.
    ListFilterResult titles = f.Run(false, &*table);
    CHECK_FALSE(titles.launchBoxUsed);
    CHECK(titles.matched == 0);
    CHECK(titles.launchBoxNote.find("title only") != std::string::npos);
    CHECK(f.State() == "Mystery Voyage (USA) out -1; Other Quest out -1; ");
    // With the data the alternate name of LaunchBox finds the game.
    ListFilterResult ids = f.Run(true, &*table);
    INFO(ids.launchBoxNote);
    REQUIRE_FALSE(ids.failed);
    CHECK(ids.launchBoxUsed);
    CHECK(ids.matchedByLaunchBox == 1);
    CHECK(f.State() == "Mystery Voyage (USA) in 0; Other Quest out -1; ");
    // No Metadata.xml: title scores only, and the result says why.
    std::filesystem::remove(cache / "LaunchBox" / "Metadata.xml");
    const ListFilterResult none = f.Run(true, &*table);
    CHECK_FALSE(none.launchBoxUsed);
    CHECK(none.launchBoxNote.find("no Metadata.xml") != std::string::npos);
}

TEST_CASE("Filter By List File leaves the games of sources of extra games alone")
{
    Fixture f("FilterExtra");
    RetroFolderSource* hacks = f.project.AddFolder("Hacks", "files/hacks", true, false);
    hacks->SetNewGamesNotIncluded(true);
    RetroFolderSource* main = f.project.AddFolder("Main", "files/main", true, false);
    const auto of = [](RetroGame* game, const RetroFolderSource* source) { game->SetSourceForRomRef(ObjectRef{source->Id(), nullptr}); };
    of(f.Game("Alpha Quest", false), main);
    of(f.Game("Beta Quest"), main);
    of(f.Game("Alpha Quest (Hack)", true), hacks);   // ticked, and named by the list
    of(f.Game("Gamma Quest", false), hacks);         // not ticked, and named by the list
    of(f.Game("Delta Quest", true), hacks);          // ticked, not named
    f.List("Alpha Quest\nGamma Quest\n");
    f.project.Save();

    const ListFilterResult result = f.Run();
    INFO(result.SummaryText());
    CHECK(result.leftAlone == 3);
    CHECK(result.gamesLooked == 2);
    CHECK(result.included == 1);
    CHECK(result.excluded == 1);
    CHECK(result.unmatched == std::vector<std::string>{"Gamma Quest"});
    CHECK(f.State() == "Alpha Quest in 0; Beta Quest out -1; Alpha Quest (Hack) in -1; Gamma Quest out -1; Delta Quest in -1; ");
    CHECK(result.SummaryText().find("3 games of sources with NewGamesNotIncluded left alone") != std::string::npos);
    CHECK_FALSE(f.Run().ChangedProject());

    // With the setting off they are games like the others.
    hacks->SetNewGamesNotIncluded(false);
    const ListFilterResult off = f.Run();
    CHECK(off.leftAlone == 0);
    CHECK(off.gamesLooked == 5);
    CHECK(off.SummaryText().find("NewGamesNotIncluded") == std::string::npos);
}

TEST_CASE("Filter By List File on a system with extra games only changes nothing; a game of a removed source is filtered")
{
    Fixture f("FilterExtraOnly");
    RetroFolderSource* hacks = f.project.AddFolder("Hacks", "files/hacks", true, false);
    hacks->SetNewGamesNotIncluded(true);
    f.Game("Alpha Quest", false)->SetSourceForRomRef(ObjectRef{hacks->Id(), nullptr});
    f.Game("Beta Quest", true)->SetSourceForRomRef(ObjectRef{hacks->Id(), nullptr});
    f.List("Alpha Quest\n");
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();

    const ListFilterResult result = f.Run();
    INFO(result.SummaryText());
    REQUIRE_FALSE(result.failed);
    CHECK(result.leftAlone == 2);
    CHECK(result.gamesLooked == 0);
    CHECK_FALSE(result.ChangedProject());
    CHECK(f.project.Stack().Count() == commands);
    CHECK_FALSE(f.project.Document().IsDirty());
    CHECK(f.State() == "Alpha Quest out -1; Beta Quest in -1; ");

    // SourceForRom of a source that is gone: an ordinary game.
    f.Game("Gamma Quest")->SetSourceForRomRef(ObjectRef{UniqueId(0x7777), nullptr});
    const ListFilterResult orphan = f.Run();
    CHECK(orphan.gamesLooked == 1);
    CHECK(orphan.leftAlone == 2);
}
