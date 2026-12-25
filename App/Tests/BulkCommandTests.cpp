// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Curation/BulkApplier.h"
#include "Curation/BulkCommandNames.h"
#include "Curation/BulkPlanner.h"
#include "Curation/BulkRunner.h"
#include "Curation/BulkService.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroTreeColumns.h"
#include "GDMainThreadQueue.h"
#include "Support/TestImportProject.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

struct Fixture
{
    TestImportProject project;
    RetroSystem* snes = nullptr;
    RetroSystem* nes = nullptr;

    explicit Fixture(const std::string& name) : project(name)
    {
        snes = project.AddSystem("snes");
        nes = project.AddSystem("nes");
    }

    RetroGame* Game(RetroSystem* system, const std::string& name, bool included = true, float rating = 0.0f, int ranking = -1)
    {
        RetroGame* game = project.AddGame(system, name, "./" + name + ".sfc", included);
        game->SetRating(rating);
        game->SetOurRanking(ranking);
        return game;
    }

    BulkResult Run(BulkCommandKind kind, std::vector<RetroSystem*> systems, std::vector<RetroGame*> games = {}, BulkOptions options = {})
    {
        BulkRequest request;
        request.kind = kind;
        request.options = std::move(options);
        for (const RetroSystem* system : systems)
            request.systems.push_back(system->Id());
        for (const RetroGame* game : games)
            request.games.push_back(game->Id());
        return BulkService::Run(project.Document(), project.Stack(), request);
    }

    static std::string Names(const RetroSystem& system)
    {
        std::string text;
        for (const auto& child : system.Children())
            text += child->Name() + ";";
        return text;
    }

    static std::string Included(const RetroSystem& system)
    {
        std::string text;
        for (const auto& child : system.Children())
            text += dynamic_cast<const RetroGame*>(child.get())->IsIncluded() ? "1" : "0";
        return text;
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
    std::string Shown() { return Games().TreeCell(RetroTreeColumns::Games).text; }
};

} // namespace

TEST_CASE("Include All and Exclude All change the games, not the system, in one undo step; a repeat plans nothing")
{
    Fixture f("BulkIncludeAll");
    f.Game(f.snes, "Alpha", true);
    f.Game(f.snes, "Beta", false);
    f.Game(f.snes, "Gamma", false);
    f.Game(f.nes, "Delta", true);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();
    CHECK(f.Shown() == "2");

    const BulkResult included = f.Run(BulkCommandKind::IncludeAll, {f.snes});
    CHECK(included.gamesChanged == 2);
    CHECK(included.gamesLooked == 3);
    CHECK(Fixture::Included(*f.snes) == "111");
    CHECK(Fixture::Included(*f.nes) == "1");
    CHECK(f.snes->IsIncluded());
    CHECK(f.project.Stack().Count() == commands + 1);
    CHECK(f.project.Stack().UndoText().find("Include All") != std::string::npos);
    REQUIRE(included.lines.size() == 1);
    CHECK(included.lines[0] == "snes: 2 included, 1 already included");
    CHECK(f.Shown() == "4");

    // A repeat plans nothing and adds no undo step.
    const BulkResult again = f.Run(BulkCommandKind::IncludeAll, {f.snes});
    CHECK(again.gamesChanged == 0);
    CHECK(f.project.Stack().Count() == commands + 1);

    f.project.Stack().Undo();
    CHECK(Fixture::Included(*f.snes) == "100");
    CHECK(f.Shown() == "2");
    CHECK_FALSE(f.project.Document().IsDirty());
    f.project.Stack().Redo();
    CHECK(Fixture::Included(*f.snes) == "111");
    CHECK(f.Shown() == "4");

    const BulkResult excluded = f.Run(BulkCommandKind::ExcludeAll, {f.snes, f.nes});
    CHECK(excluded.gamesChanged == 4);
    CHECK(excluded.systemsLooked == 2);
    CHECK(excluded.lines == std::vector<std::string>{"snes: 3 excluded, 0 already excluded", "nes: 1 excluded, 0 already excluded"});
    CHECK(f.Shown() == "0");
    CHECK(f.snes->IsIncluded());
    f.project.Stack().Undo();
    CHECK(f.Shown() == "4");
}

TEST_CASE("Single games and a game of a system that is also named count once; a game outside a system is left alone")
{
    Fixture f("BulkSingles");
    RetroGame* a = f.Game(f.snes, "Alpha", true);
    RetroGame* b = f.Game(f.snes, "Beta", true);
    RetroGame* c = f.Game(f.nes, "Gamma", true);
    f.Game(f.nes, "Delta", true);
    // a and b alone; c's system is not named, so only c; b again is a duplicate.
    const BulkResult result = f.Run(BulkCommandKind::ExcludeAll, {}, {a, b, b, c});
    CHECK(result.gamesChanged == 3);
    CHECK(Fixture::Included(*f.snes) == "00");
    CHECK(Fixture::Included(*f.nes) == "01");
    f.project.Stack().Undo();
    // The system named as a whole takes its games; a game of it named too is not counted twice.
    const BulkResult both = f.Run(BulkCommandKind::ExcludeAll, {f.snes}, {a});
    CHECK(both.gamesLooked == 2);
    CHECK(both.gamesChanged == 2);
}

TEST_CASE("Exclude Low Rated keeps the rated, the listed companies and (by default) the unrated, and is one undo step")
{
    Fixture f("BulkLowRated");
    RetroGame* low = f.Game(f.snes, "Low", true, 0.2f);
    RetroGame* high = f.Game(f.snes, "High", true, 0.8f);
    RetroGame* edge = f.Game(f.snes, "Edge", true, 0.4f);
    RetroGame* unrated = f.Game(f.snes, "Unrated", true, 0.0f);
    RetroGame* company = f.Game(f.snes, "Company", true, 0.1f);
    company->SetPublisher("NINTENDO of America");
    RetroGame* dev = f.Game(f.snes, "Dev", true, 0.1f);
    dev->SetDeveloper("Some Capcom Team");
    RetroGame* already = f.Game(f.snes, "Already", false, 0.1f);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();

    const BulkResult result = f.Run(BulkCommandKind::ExcludeLowRated, {f.snes});
    CHECK(result.gamesChanged == 1);
    CHECK_FALSE(low->IsIncluded());
    CHECK(high->IsIncluded());
    CHECK(edge->IsIncluded()); // 0.4 is not below 0.4
    CHECK(unrated->IsIncluded());
    CHECK(company->IsIncluded());
    CHECK(dev->IsIncluded());
    CHECK_FALSE(already->IsIncluded());
    CHECK(f.project.Stack().Count() == commands + 1);
    CHECK(f.project.Stack().UndoText().find("Exclude Low Rated") != std::string::npos);
    REQUIRE(result.lines.size() == 1);
    CHECK(result.lines[0] == "snes: 1 excluded, 5 kept (2 low rated but by a company in the keep list)");

    // Again: nothing, no undo step.
    CHECK(f.Run(BulkCommandKind::ExcludeLowRated, {f.snes}).gamesChanged == 0);
    CHECK(f.project.Stack().Count() == commands + 1);
    f.project.Stack().Undo();
    CHECK(low->IsIncluded());

    // The options: a higher threshold, an empty keep list, unrated excluded.
    BulkOptions options;
    options.lowRatedBelow = 0.5f;
    options.keepCompanies = {"", "  "};
    options.excludeUnrated = true;
    const BulkResult strict = f.Run(BulkCommandKind::ExcludeLowRated, {f.snes}, {}, options);
    // Low, Edge, Unrated, Company and Dev; an empty entry in the keep list matches nothing.
    CHECK(strict.gamesChanged == 5);
    CHECK(high->IsIncluded());
}

TEST_CASE("Order Alphabetically and Order By Ranking reorder the games in one undo step and put other children where they are")
{
    Fixture f("BulkOrder");
    f.Game(f.snes, "banana", true, 0.0f, 2);
    f.Game(f.snes, "Cherry", true, 0.0f, -1);
    f.Game(f.snes, "apple", true, 0.0f, 0);
    f.Game(f.snes, "Date", true, 0.0f, 1);
    f.Game(f.snes, "Apple", true, 0.0f, -1);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();

    const BulkResult alpha = f.Run(BulkCommandKind::OrderAlphabetically, {f.snes});
    CHECK(alpha.systemsReordered == 1);
    // Case-insensitive; equal ignoring case: the exact text decides ("Apple" before "apple").
    CHECK(Fixture::Names(*f.snes) == "Apple;apple;banana;Cherry;Date;");
    CHECK(f.project.Stack().Count() == commands + 1);
    CHECK(f.project.Stack().UndoText().find("Order Alphabetically") != std::string::npos);
    CHECK(f.project.Document().IsDirty());
    CHECK(f.Run(BulkCommandKind::OrderAlphabetically, {f.snes}).systemsReordered == 0);
    CHECK(f.project.Stack().Count() == commands + 1);
    f.project.Stack().Undo();
    CHECK(Fixture::Names(*f.snes) == "banana;Cherry;apple;Date;Apple;");
    CHECK_FALSE(f.project.Document().IsDirty());
    f.project.Stack().Redo();
    CHECK(Fixture::Names(*f.snes) == "Apple;apple;banana;Cherry;Date;");

    const BulkResult rank = f.Run(BulkCommandKind::OrderByRanking, {f.snes});
    CHECK(rank.systemsReordered == 1);
    // 0, 1, 2 then the unranked ones alphabetically.
    CHECK(Fixture::Names(*f.snes) == "apple;Date;banana;Apple;Cherry;");
    f.project.Stack().Undo();
    CHECK(Fixture::Names(*f.snes) == "Apple;apple;banana;Cherry;Date;");
    f.project.Stack().Undo();
    CHECK(Fixture::Names(*f.snes) == "banana;Cherry;apple;Date;Apple;");
}

TEST_CASE("Order By Ranking does nothing and says so when no game of the system is ranked")
{
    Fixture f("BulkOrderNoRank");
    f.Game(f.snes, "b");
    f.Game(f.snes, "a");
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();
    const BulkResult result = f.Run(BulkCommandKind::OrderByRanking, {f.snes});
    CHECK(result.systemsReordered == 0);
    CHECK(Fixture::Names(*f.snes) == "b;a;");
    REQUIRE(result.lines.size() == 1);
    CHECK(result.lines[0] == "snes: no game has a ranking; not reordered");
    CHECK(f.project.Stack().Count() == commands);
}

TEST_CASE("Ordering keeps the order after a save and a load")
{
    Fixture f("BulkOrderSave");
    for (const char* name : {"d", "b", "a", "c"})
        f.Game(f.snes, name);
    f.project.Save();
    (void)f.Run(BulkCommandKind::OrderAlphabetically, {f.snes});
    const std::filesystem::path snapshot = f.project.SaveSnapshot("ordered");
    GDDocument copy("Copy");
    CHECK(f.project.DifferenceFrom(snapshot, copy).empty());
    CHECK(Fixture::Names(*f.snes) == "a;b;c;d;");
}

TEST_CASE("The favourite and kid-game commands clear MakeFavorite / MakeKidGame or copy the device's flags over them")
{
    Fixture f("BulkFavorites");
    RetroGame* a = f.Game(f.snes, "A");
    RetroGame* b = f.Game(f.snes, "B");
    RetroGame* c = f.Game(f.snes, "C");
    a->SetMakeFavorite(true);
    b->SetMakeFavorite(true);
    b->SetIsFavorite(true);
    c->SetIsFavorite(true);
    a->SetMakeKidGame(true);
    c->SetIsKidGame(true);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();

    // Copy: MakeFavorite becomes IsFavorite for every game, A loses its flag (as in the old tool).
    const BulkResult copy = f.Run(BulkCommandKind::CopyFavorites, {f.snes});
    CHECK(copy.gamesChanged == 2);
    CHECK_FALSE(a->MakeFavorite());
    CHECK(b->MakeFavorite());
    CHECK(c->MakeFavorite());
    CHECK(copy.lines[0] == "snes: 2 changed, 1 already equal");
    CHECK(f.project.Stack().UndoText().find("Copy Favorites") != std::string::npos);
    CHECK(f.Run(BulkCommandKind::CopyFavorites, {f.snes}).gamesChanged == 0);
    CHECK(f.project.Stack().Count() == commands + 1);

    const BulkResult clear = f.Run(BulkCommandKind::ClearFavorites, {f.snes});
    CHECK(clear.gamesChanged == 2);
    CHECK_FALSE(b->MakeFavorite());
    CHECK(b->IsFavorite()); // the device's flag is not touched
    CHECK(clear.lines[0] == "snes: 2 cleared, 1 not set");

    f.project.Stack().Undo();
    CHECK(b->MakeFavorite());
    f.project.Stack().Undo();
    CHECK(a->MakeFavorite());
    CHECK_FALSE(c->MakeFavorite());

    CHECK(f.Run(BulkCommandKind::CopyKidGames, {f.snes}).gamesChanged == 2);
    CHECK_FALSE(a->MakeKidGame());
    CHECK(c->MakeKidGame());
    CHECK(f.Run(BulkCommandKind::ClearKidGames, {f.snes}).gamesChanged == 1);
    CHECK_FALSE(c->MakeKidGame());
    CHECK(c->IsKidGame());
}

TEST_CASE("The included-games count is right after each command and after undo and redo")
{
    Fixture f("BulkCounts");
    for (int i = 0; i < 10; ++i)
        f.Game(f.snes, "Quest " + std::to_string(i), i < 6, i < 3 ? 0.1f : 0.9f);
    CHECK(f.Shown() == "6");
    const BulkResult result = f.Run(BulkCommandKind::ExcludeLowRated, {f.snes});
    CHECK(result.gamesChanged == 3);
    CHECK(f.Shown() == "3");
    f.project.Stack().Undo();
    CHECK(f.Shown() == "6");
    f.project.Stack().Redo();
    CHECK(f.Shown() == "3");
    (void)f.Run(BulkCommandKind::IncludeAll, {f.snes});
    CHECK(f.Shown() == "10");
}

TEST_CASE("A game or system that is gone when the plan is applied is skipped with a note")
{
    Fixture f("BulkSkip");
    f.Game(f.snes, "A");
    RetroGame* b = f.Game(f.snes, "B");
    BulkRequest request;
    request.kind = BulkCommandKind::ExcludeAll;
    request.systems.push_back(f.snes->Id());
    BulkPlan plan = BulkPlanner::Plan(f.project.Document(), request);
    REQUIRE(plan.changes.size() == 2);
    plan.changes[1].game = UniqueId::Generate();
    (void)b;
    const BulkResult result = BulkService::Apply(f.project.Document(), f.project.Stack(), std::move(plan));
    CHECK(result.gamesChanged == 1);
    CHECK(result.skipped == 1);
    REQUIRE(result.notes.size() == 1);
}

TEST_CASE("BulkRunner applies in slices, is one undo step, and a cancel in the middle restores the project")
{
    Fixture f("BulkRunner");
    for (int i = 0; i < 60; ++i)
        f.Game(f.snes, "Quest " + std::to_string(i), true);
    f.project.Save();
    const std::size_t commands = f.project.Stack().Count();
    BulkRequest request;
    request.kind = BulkCommandKind::ExcludeAll;
    request.systems.push_back(f.snes->Id());

    GDMainThreadQueue queue;
    {
        BulkRunner runner(queue, f.project.Document(), f.project.Stack(), BulkPlanner::Plan(f.project.Document(), request));
        runner.SetSliceBudget(std::chrono::milliseconds(0)); // one step per slice
        bool finished = false;
        BulkResult seen;
        struct Listener : SignalReceiver
        {
            bool* finished;
            BulkResult* seen;
            void OnFinished(const BulkResult& result)
            {
                *finished = true;
                *seen = result;
            }
        } listener;
        listener.finished = &finished;
        listener.seen = &seen;
        runner.Finished.Connect(&listener, &Listener::OnFinished);
        runner.Start();
        int slices = 0;
        while (!finished && slices < 1000)
        {
            queue.Drain();
            ++slices;
        }
        CHECK(finished);
        CHECK(slices >= 60);
        CHECK(seen.gamesChanged == 60);
        CHECK(f.project.Stack().Count() == commands + 1);
    }
    f.project.Stack().Undo();
    CHECK(Fixture::Included(*f.snes).find('0') == std::string::npos);

    {
        BulkRunner runner(queue, f.project.Document(), f.project.Stack(), BulkPlanner::Plan(f.project.Document(), request));
        runner.SetSliceBudget(std::chrono::milliseconds(0));
        runner.Start();
        queue.Drain();
        queue.Drain();
        runner.Cancel();
        while (!runner.IsFinished())
            queue.Drain();
        CHECK(runner.Result().cancelled);
    }
    CHECK(Fixture::Included(*f.snes).find('0') == std::string::npos);
    CHECK(f.project.Stack().Count() == commands + 1);
    CHECK_FALSE(f.project.Document().IsDirty());
}

TEST_CASE("The bulk commands have distinct ids, labels and descriptions")
{
    std::vector<std::string> ids;
    for (BulkCommandKind kind : {BulkCommandKind::IncludeAll, BulkCommandKind::ExcludeAll, BulkCommandKind::ExcludeLowRated, BulkCommandKind::OrderAlphabetically,
                                 BulkCommandKind::OrderByRanking, BulkCommandKind::ClearFavorites, BulkCommandKind::CopyFavorites, BulkCommandKind::ClearKidGames,
                                 BulkCommandKind::CopyKidGames})
    {
        ids.emplace_back(BulkCommandNames::Id(kind));
        CHECK_FALSE(BulkCommandNames::Label(kind).empty());
        CHECK_FALSE(BulkCommandNames::Description(kind).empty());
    }
    std::ranges::sort(ids);
    CHECK(std::ranges::adjacent_find(ids) == ids.end());
}
