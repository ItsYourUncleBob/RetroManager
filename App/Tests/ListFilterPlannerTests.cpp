// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <map>
#include <string>
#include <vector>

#include "Curation/ListFileReader.h"
#include "Curation/ListFilterPlanner.h"
#include "GameNames/LaunchBoxIndexBuilder.h"
#include "Support/TestFolder.h"
#include "Support/TestImportProject.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A snapshot of made-up games, and what the plan does to them by name.
struct Case
{
    ListFilterSnapshot snapshot;
    std::uint64_t nextId = 1;

    Case()
    {
        snapshot.systemName = "snes";
        snapshot.systemFolder = "snes";
        snapshot.platforms = {"Test Console"};
    }

    // The id of the game is its position, so that it can be found again.
    void Game(const std::string& name, const std::string& rom = {}, bool included = true, std::int32_t ranking = -1)
    {
        ListFilterGameInfo game;
        game.id = GenericData::UniqueId(nextId++);
        game.name = name;
        game.romPath = rom.empty() ? "./" + name + ".sfc" : rom;
        game.isIncluded = included;
        game.ourRanking = ranking;
        snapshot.games.push_back(game);
    }

    ListFilterPlan Plan(const std::string& list, const LaunchBoxNameIndex* index = nullptr) const
    {
        return ListFilterPlanner::Plan(snapshot, ListFileReader::Parse(list), index, nullptr);
    }

    // The ranking the plan gives each game, by name (-1 when excluded without a rank); games the plan does not change keep theirs.
    std::map<std::string, std::int32_t> Rankings(const ListFilterPlan& plan) const
    {
        std::map<std::string, std::int32_t> result;
        for (const ListFilterGameInfo& game : snapshot.games)
        {
            result[game.name] = game.ourRanking;
            for (const ListFilterChange& change : plan.changes)
            {
                if (change.gameId == game.id)
                    result[game.name] = change.ranking;
            }
        }
        return result;
    }

    // The names of the games that are included afterwards.
    std::vector<std::string> Included(const ListFilterPlan& plan) const
    {
        std::vector<std::string> names;
        for (const ListFilterGameInfo& game : snapshot.games)
        {
            bool included = game.isIncluded;
            for (const ListFilterChange& change : plan.changes)
            {
                if (change.gameId == game.id)
                    included = change.include;
            }
            if (included)
                names.push_back(game.name);
        }
        return names;
    }
};

} // namespace

TEST_CASE("Exact titles are ranked in list order and the others are excluded")
{
    Case c;
    c.Game("Gamma Quest");
    c.Game("Alpha Quest");
    c.Game("Beta Quest");
    c.Game("Delta Quest");
    const ListFilterPlan plan = c.Plan("# the best\nAlpha Quest\nBeta Quest\nGamma Quest\n");
    CHECK(c.Rankings(plan) == std::map<std::string, std::int32_t>{{"Alpha Quest", 0}, {"Beta Quest", 1}, {"Gamma Quest", 2}, {"Delta Quest", -1}});
    CHECK(c.Included(plan) == std::vector<std::string>{"Gamma Quest", "Alpha Quest", "Beta Quest"});
    CHECK(plan.counts.included == 3);
    CHECK(plan.counts.excluded == 1);
    CHECK(plan.counts.matched == 3);
    CHECK(plan.counts.matchedByTitle == 3);
    CHECK(plan.counts.matchedByLaunchBox == 0);
    CHECK(plan.counts.unmatched.empty());
    CHECK(plan.counts.lowConfidence.empty());
    CHECK(plan.counts.gamesLooked == 4);
    CHECK(plan.counts.listEntries == 3);
    CHECK(plan.counts.commentLines == 1);
    CHECK_FALSE(plan.counts.launchBoxUsed);
}

TEST_CASE("Names with region and revision tags, ROM file names and identified names match")
{
    Case c;
    c.Game("Alpha Quest (USA) (Rev 1)");
    c.Game("Weird Name", "./Beta Quest (Europe).sfc");
    c.Game("file_gamma", "./file_gamma.sfc");
    c.snapshot.games.back().identifiedName = "Gamma Quest (Japan)";
    c.Game("Delta Quest, The");
    const ListFilterPlan plan = c.Plan("Alpha Quest\nBeta Quest\nGamma Quest\nThe Delta Quest\n");
    CHECK(c.Included(plan).size() == 4);
    CHECK(plan.counts.matched == 4);
    CHECK(plan.counts.unmatched.empty());
    // A trailing article against a leading one scores 0.97: not low confidence.
    CHECK(plan.counts.lowConfidence.empty());
}

TEST_CASE("Aliases name the same game")
{
    Case c;
    c.Game("Zeta Adventures");
    const ListFilterPlan plan = c.Plan("Zeta Odyssey: Zeta Adventures: Zeta Journey\nZeta Odyssey\n");
    CHECK(plan.counts.matched == 1);
    // The second entry is a different title: the game is not under that name.
    CHECK(plan.counts.unmatched == std::vector<std::string>{"Zeta Odyssey"});
}

TEST_CASE("A sequel is not matched to the wrong number")
{
    Case c;
    c.Game("Alpha Quest");
    c.Game("Alpha Quest 2");
    c.Game("Alpha Quest III (Europe)");
    c.Game("Alpha Quest Turbo");
    const ListFilterPlan plan = c.Plan("Alpha Quest III\nAlpha Quest II\nAlpha Quest\n");
    const std::map<std::string, std::int32_t> ranks = c.Rankings(plan);
    CHECK(ranks.at("Alpha Quest III (Europe)") == 0);
    CHECK(ranks.at("Alpha Quest 2") == 1);
    CHECK(ranks.at("Alpha Quest") == 2);
    CHECK(ranks.at("Alpha Quest Turbo") == -1);
    // A list that names only the first game does not take the sequels.
    const ListFilterPlan only = c.Plan("Alpha Quest\n");
    CHECK(c.Included(only) == std::vector<std::string>{"Alpha Quest"});
    CHECK(only.counts.excluded == 3);
}

TEST_CASE("The threshold: a subtitle that shares a word matches, one that shares none does not")
{
    Case c;
    c.Game("Hero - Tower of Many Dark Hidden Old Things");
    c.Game("Villain - Castle");
    // Shares one word of one and six: 0.72 + 0.2 * 2/7, a match below the low-confidence line.
    const ListFilterPlan plan = c.Plan("Hero - Tower\nVillain - Dungeon\n");
    CHECK(plan.counts.matched == 1);
    CHECK(plan.counts.unmatched == std::vector<std::string>{"Villain - Dungeon"});
    REQUIRE(plan.counts.lowConfidence.size() == 1);
    CHECK(plan.counts.lowConfidence[0].listTitle == "Hero - Tower");
    CHECK(plan.counts.lowConfidence[0].gameName == "Hero - Tower of Many Dark Hidden Old Things");
    CHECK(plan.counts.lowConfidence[0].score == doctest::Approx(0.72f + 0.2f * 2.0f / 7.0f));
    CHECK(plan.counts.lowConfidence[0].rank == 0);
    CHECK_FALSE(plan.counts.lowConfidence[0].byLaunchBox);
    // 0.90 (one side has no subtitle) is a match and not low confidence.
    Case d;
    d.Game("Hero - Tower");
    const ListFilterPlan omitted = d.Plan("Hero\n");
    CHECK(omitted.counts.matched == 1);
    CHECK(omitted.counts.lowConfidence.empty());
}

TEST_CASE("The best score wins the game wherever the entry is in the list")
{
    Case c;
    c.Game("Alpha Quest - Dark Tower");
    c.Game("Alpha Quest");
    // Entry 1 matches both games (1.0 and 0.90), entry 2 as well (1.0 and 0.90): an early loose match does not take the better one's game.
    const ListFilterPlan plan = c.Plan("Alpha Quest\nAlpha Quest - Dark Tower\n");
    const std::map<std::string, std::int32_t> ranks = c.Rankings(plan);
    CHECK(ranks.at("Alpha Quest") == 0);
    CHECK(ranks.at("Alpha Quest - Dark Tower") == 1);
    CHECK(plan.counts.matched == 2);
    // At equal scores the entry earlier in the list takes the game.
    Case d;
    d.Game("Alpha Quest");
    const ListFilterPlan tie = d.Plan("Alpha Quest\nAlpha Quest (Japan)\n");
    CHECK(tie.counts.matched == 1);
    CHECK(tie.counts.unmatched == std::vector<std::string>{"Alpha Quest (Japan)"});
}

TEST_CASE("MaxGamesToKeep keeps the first ranks and still ranks the rest")
{
    Case c;
    for (const char* name : {"Alpha Quest", "Beta Quest", "Gamma Quest", "Delta Quest", "Spare Quest"})
        c.Game(name);
    c.snapshot.maxGamesToKeep = 2;
    const ListFilterPlan plan = c.Plan("Delta Quest\nGamma Quest\nBeta Quest\nAlpha Quest\n");
    CHECK(c.Included(plan) == std::vector<std::string>{"Gamma Quest", "Delta Quest"});
    const std::map<std::string, std::int32_t> ranks = c.Rankings(plan);
    CHECK(ranks.at("Delta Quest") == 0);
    CHECK(ranks.at("Gamma Quest") == 1);
    CHECK(ranks.at("Beta Quest") == 2);
    CHECK(ranks.at("Alpha Quest") == 3);
    CHECK(ranks.at("Spare Quest") == -1);
    CHECK(plan.counts.included == 2);
    CHECK(plan.counts.excluded == 3);
    CHECK(plan.counts.cutByLimit == 2);
    CHECK(plan.counts.maxGamesToKeep == 2);
    c.snapshot.maxGamesToKeep = 0;
    const ListFilterPlan unlimited = c.Plan("Delta Quest\nGamma Quest\nBeta Quest\nAlpha Quest\n");
    CHECK(unlimited.counts.included == 4);
    CHECK(unlimited.counts.cutByLimit == 0);
    c.snapshot.maxGamesToKeep = 10;
    CHECK(c.Plan("Delta Quest\n").counts.cutByLimit == 0);
}

TEST_CASE("Several ROMs of one title: one is kept, chosen by the region priority")
{
    Case c;
    c.Game("Alpha Quest (Europe)");
    c.Game("Alpha Quest (Japan)");
    c.Game("Alpha Quest (USA)");
    c.snapshot.regionPriority = {RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::Japan};
    ListFilterPlan plan = c.Plan("Alpha Quest\n");
    CHECK(c.Included(plan) == std::vector<std::string>{"Alpha Quest (USA)"});
    CHECK(plan.counts.excluded == 2);
    c.snapshot.regionPriority = {RegionEnum::Japan, RegionEnum::Europe};
    CHECK(c.Included(c.Plan("Alpha Quest\n")) == std::vector<std::string>{"Alpha Quest (Japan)"});
    c.snapshot.regionPriority = {RegionEnum::World, RegionEnum::Europe};
    CHECK(c.Included(c.Plan("Alpha Quest\n")) == std::vector<std::string>{"Alpha Quest (Europe)"});
    // No priority: the first game of the system.
    c.snapshot.regionPriority = {};
    CHECK(c.Included(c.Plan("Alpha Quest\n")) == std::vector<std::string>{"Alpha Quest (Europe)"});
    // A game with no region tag ranks last unless the Region property says it.
    Case d;
    d.Game("Beta Quest");
    d.Game("Beta Quest (USA)");
    d.snapshot.regionPriority = {RegionEnum::NorthAmerica};
    CHECK(d.Included(d.Plan("Beta Quest\n")) == std::vector<std::string>{"Beta Quest (USA)"});
    d.snapshot.games[0].region = "us";
    d.snapshot.regionPriority = {RegionEnum::Japan, RegionEnum::NorthAmerica};
    // Both are North America now and tie on region: the first game of the system.
    CHECK(d.Included(d.Plan("Beta Quest\n")) == std::vector<std::string>{"Beta Quest"});
}

TEST_CASE("A beta, prototype or demo loses to a release of the same title")
{
    Case c;
    c.Game("Alpha Quest (USA) (Beta)");
    c.Game("Alpha Quest (USA)");
    c.Game("Alpha Quest (USA) (Proto)");
    c.snapshot.regionPriority = {RegionEnum::NorthAmerica};
    CHECK(c.Included(c.Plan("Alpha Quest\n")) == std::vector<std::string>{"Alpha Quest (USA)"});
}

TEST_CASE("Games that are included or excluded already: the filter decides every game")
{
    Case c;
    c.Game("Alpha Quest", {}, /*included*/ false, -1);
    c.Game("Beta Quest", {}, true, 7);
    c.Game("Gamma Quest", {}, true, 1);
    c.Game("Delta Quest", {}, false, 0);
    const ListFilterPlan plan = c.Plan("Alpha Quest\nGamma Quest\n");
    CHECK(c.Included(plan) == std::vector<std::string>{"Alpha Quest", "Gamma Quest"});
    const std::map<std::string, std::int32_t> ranks = c.Rankings(plan);
    CHECK(ranks.at("Alpha Quest") == 0);
    CHECK(ranks.at("Beta Quest") == -1);
    CHECK(ranks.at("Gamma Quest") == 1);
    CHECK(ranks.at("Delta Quest") == -1);
    // Gamma Quest is already as the list wants it; Delta Quest stays excluded and only loses its rank.
    CHECK(plan.changes.size() == 3);
    // Applying the result gives a plan with no changes.
    Case again;
    again.Game("Alpha Quest", {}, true, 0);
    again.Game("Beta Quest", {}, false, -1);
    again.Game("Gamma Quest", {}, true, 1);
    again.Game("Delta Quest", {}, false, -1);
    CHECK(again.Plan("Alpha Quest\nGamma Quest\n").changes.empty());
}

TEST_CASE("A list longer than the system leaves the rest unmatched")
{
    Case c;
    c.Game("Alpha Quest");
    c.Game("Beta Quest");
    const ListFilterPlan plan = c.Plan("Alpha Quest\nMissing One\nBeta Quest\nMissing Two\nMissing Three\n");
    CHECK(plan.counts.matched == 2);
    CHECK(plan.counts.unmatched == std::vector<std::string>{"Missing One", "Missing Two", "Missing Three"});
    // Ranks are dense over the matched entries.
    const std::map<std::string, std::int32_t> ranks = c.Rankings(plan);
    CHECK(ranks.at("Alpha Quest") == 0);
    CHECK(ranks.at("Beta Quest") == 1);
}

TEST_CASE("An empty list or an empty system")
{
    Case c;
    c.Game("Alpha Quest");
    const ListFilterPlan none = c.Plan("# nothing\n");
    CHECK(none.counts.included == 0);
    CHECK(none.counts.excluded == 1);
    CHECK(c.Included(none).empty());
    Case empty;
    const ListFilterPlan plan = empty.Plan("Alpha Quest\n");
    CHECK(plan.changes.empty());
    CHECK(plan.counts.unmatched.size() == 1);
}

TEST_CASE("The plan can be cancelled")
{
    Case c;
    for (int i = 0; i < 200; ++i)
        c.Game("Quest Number " + std::to_string(i));
    std::atomic<bool> cancel{true};
    const ListFilterPlan plan = ListFilterPlanner::Plan(c.snapshot, ListFileReader::Parse("Quest Number 1\n"), nullptr, &cancel);
    CHECK(plan.cancelled);
    CHECK(plan.changes.empty());
}

TEST_CASE("LaunchBox ids match what the titles cannot, and are optional")
{
    TestFolder folder("PlannerLaunchBox");
    TestImportProject::WriteText(folder.Path() / "Metadata.xml",
                                 "<LaunchBox>\n"
                                 "<Game><Name>Dark Journey</Name><DatabaseID>1</DatabaseID><Platform>Test Console</Platform></Game>\n"
                                 "<Game><Name>Plain Quest</Name><DatabaseID>2</DatabaseID><Platform>Test Console</Platform></Game>\n"
                                 "<Game><Name>Dark Journey</Name><DatabaseID>3</DatabaseID><Platform>Other Console</Platform></Game>\n"
                                 "<GameAlternateName><AlternateName>Mystery Voyage</AlternateName><DatabaseID>1</DatabaseID></GameAlternateName>\n"
                                 "</LaunchBox>\n");
    auto built = LaunchBoxIndexBuilder::Build(folder.Path(), nullptr);
    REQUIRE(built.has_value());
    const LaunchBoxNameIndex& index = **built;

    Case c;
    c.Game("Mystery Voyage (USA)");
    c.Game("Plain Quest (Europe)");
    c.Game("Unrelated");
    const std::string list = "Dark Journey\nPlain Quest\n";
    // Without the index only the second entry has a game; the first is a different title.
    const ListFilterPlan titles = c.Plan(list);
    CHECK(titles.counts.matched == 1);
    CHECK(titles.counts.unmatched == std::vector<std::string>{"Dark Journey"});
    // With it the names LaunchBox knows for the game join the title keys: Dark Journey and Mystery Voyage are one game.
    const ListFilterPlan ids = c.Plan(list, &index);
    CHECK(ids.counts.launchBoxUsed);
    CHECK(ids.counts.launchBoxGames == 3);
    CHECK(ids.counts.matched == 2);
    CHECK(ids.counts.matchedByLaunchBox == 2);
    CHECK(ids.counts.matchedByTitle == 0);
    CHECK(c.Included(ids) == std::vector<std::string>{"Mystery Voyage (USA)", "Plain Quest (Europe)"});
    // A system with no LaunchBox platform ignores the index.
    c.snapshot.platforms.clear();
    const ListFilterPlan noPlatform = c.Plan(list, &index);
    CHECK_FALSE(noPlatform.counts.launchBoxUsed);
    CHECK(noPlatform.counts.matched == 1);
}
