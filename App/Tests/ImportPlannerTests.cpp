// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Import/ImportPlanner.h"

using namespace RetroManager;
using GenericData::UniqueId;

namespace
{

// A snapshot with sources named A, B, C ... (ids 1, 2, ...) and one system "snes"; read data to match.
struct PlanFx
{
    ImportSnapshot snapshot;
    ImportReadData data;
    std::uint64_t nextGame = 100;

    explicit PlanFx(std::size_t sourceCount = 1, ImportCommandKind kind = ImportCommandKind::ImportData)
    {
        snapshot.kind = kind;
        for (std::size_t i = 0; i < sourceCount; ++i)
        {
            ImportSourceInfo source;
            source.id = UniqueId(1 + i);
            source.name = std::string(1, static_cast<char>('A' + i));
            source.useForRoms = true;
            source.useForMetaData = false;
            snapshot.sources.push_back(source);
        }
        ImportSystemSnapshot system;
        system.id = UniqueId(50);
        system.folderName = "snes";
        system.games.reserve(32); // the tests keep references to games while adding more
        snapshot.systems.push_back(std::move(system));
        data.lists.resize(1);
        for (auto& list : data.lists)
            list.resize(sourceCount);
        data.lists[0].resize(sourceCount);
        for (ImportListRead& list : data.lists[0])
        {
            list.entries.reserve(32);
            list.attempted = true;
            list.opened = true;
            list.found = true;
            list.hasGameList = true;
        }
    }

    ImportGameSnapshot& Game(const std::string& name, const std::string& romPath, bool included = true)
    {
        ImportGameSnapshot game;
        game.id = UniqueId(nextGame++);
        game.isIncluded = included;
        game.values.name = name;
        game.values.romPath = romPath;
        snapshot.systems[0].games.push_back(game);
        return snapshot.systems[0].games.back();
    }

    GameListEntry& Entry(std::size_t source, const std::string& romPath, const std::string& name, bool fromScan = false)
    {
        ImportEntry item;
        item.fromScan = fromScan;
        item.entry.romPath = romPath;
        item.entry.name = name;
        item.entry.description = fromScan ? "" : "described";
        std::vector<ImportEntry>& entries = data.lists[0][source].entries;
        entries.push_back(item);
        return entries.back().entry;
    }

    ImportPlan Plan() { return ImportPlanner::Plan(snapshot, data); }
};

const ImportGameUpdate* UpdateOf(const ImportPlan& plan, UniqueId id)
{
    for (const ImportGameUpdate& update : plan.updates)
    {
        if (update.gameId == id)
            return &update;
    }
    return nullptr;
}

bool Changes(const ImportGameUpdate& update, const std::string& property)
{
    for (const ImportPropertyChange& change : update.changes)
    {
        if (change.property == property)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("Planner: an entry with a new ROM path, id and name creates a game")
{
    PlanFx fx;
    fx.Entry(0, "./New Game.sfc", "New Game").screenScraperId = 5;
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 1);
    CHECK(plan.creates[0].values.name == "New Game");
    CHECK(plan.creates[0].values.romPath == "./New Game.sfc");
    CHECK(plan.creates[0].values.sourceForRom == UniqueId(1));
    CHECK(plan.creates[0].values.screenScraperId == 5);
    CHECK_FALSE(plan.creates[0].reason.empty());
    CHECK(plan.updates.empty());
    CHECK(plan.excludes.empty());
}

TEST_CASE("Planner: the match order is ROM path, ScreenScraper id, game id, hash, name")
{
    PlanFx fx;
    auto& byPath = fx.Game("By Path", "./a.sfc");
    auto& bySs = fx.Game("By Ss", "./b.sfc");
    bySs.values.screenScraperId = 77;
    auto& byId = fx.Game("By Id", "./c.sfc");
    byId.values.gameId = 88;
    auto& byHash = fx.Game("By Hash", "./d.sfc");
    byHash.values.cheevosHash = "abcdef0123456789abcdef0123456789";
    auto& byName = fx.Game("  By   NAME ", "./e.sfc");

    // Every entry has a path, an id and a name that match different games: the path decides.
    GameListEntry& first = fx.Entry(0, "./a.sfc", "By Ss");
    first.screenScraperId = 77;
    first.gameId = 88;
    first.developer = "Path Studio";
    GameListEntry& second = fx.Entry(0, "./moved-b.sfc", "Other");
    second.screenScraperId = 77;
    second.gameId = 88;
    second.developer = "Ss Studio";
    GameListEntry& third = fx.Entry(0, "./moved-c.sfc", "Other 2");
    third.gameId = 88;
    third.developer = "Id Studio";
    GameListEntry& fourth = fx.Entry(0, "./moved-d.sfc", "Other 3");
    fourth.cheevosHash = "abcdef0123456789abcdef0123456789";
    fourth.developer = "Hash Studio";
    GameListEntry& fifth = fx.Entry(0, "./moved-e.sfc", "by name");
    fifth.developer = "Name Studio";

    const ImportPlan plan = fx.Plan();
    CHECK(plan.creates.empty());
    REQUIRE(plan.updates.size() == 5);
    const auto developerOf = [&](const ImportGameSnapshot& game) { return UpdateOf(plan, game.id)->newValues.developer; };
    CHECK(developerOf(byPath) == "Path Studio");
    CHECK(developerOf(bySs) == "Ss Studio");
    CHECK(developerOf(byId) == "Id Studio");
    CHECK(developerOf(byHash) == "Hash Studio");
    CHECK(developerOf(byName) == "Name Studio");
    // The moved games got their new ROM path.
    CHECK(UpdateOf(plan, bySs.id)->newValues.romPath == "./moved-b.sfc");
    CHECK(Changes(*UpdateOf(plan, bySs.id), "RomPath"));
    CHECK(plan.relinked == 4);
}

TEST_CASE("Planner: a hash of only zeros never matches")
{
    PlanFx fx;
    fx.Game("One", "./one.sfc").values.cheevosHash = "00000000000000000000000000000000";
    fx.Entry(0, "./two.sfc", "Two").cheevosHash = "00000000000000000000000000000000";
    const ImportPlan plan = fx.Plan();
    CHECK(plan.creates.size() == 1);
    CHECK(ImportPlanner::IsUsableHash("0a"));
    CHECK_FALSE(ImportPlanner::IsUsableHash("000"));
    CHECK_FALSE(ImportPlanner::IsUsableHash(""));
}

TEST_CASE("Planner: the name key ignores case and white space only")
{
    CHECK(ImportPlanner::NameKey("  Super   Quest\t(USA) ") == "super quest (usa)");
    CHECK(ImportPlanner::NameKey("Super Quest (USA)") != ImportPlanner::NameKey("Super Quest (Europe)"));
    CHECK(ImportPlanner::NameKey("   ").empty());
}

TEST_CASE("Planner: the first source in priority order supplies a game, later ones are left out")
{
    PlanFx fx(2);
    fx.Game("Quest", "./quest.sfc");
    GameListEntry& fromA = fx.Entry(0, "./quest-a.sfc", "Quest");
    fromA.developer = "From A";
    GameListEntry& fromB = fx.Entry(1, "./quest-b.sfc", "Quest");
    fromB.developer = "From B";
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    CHECK(plan.updates[0].newValues.developer == "From A");
    CHECK(plan.updates[0].newValues.romPath == "./quest-a.sfc");
    CHECK(plan.updates[0].newValues.sourceForRom == UniqueId(1));
    CHECK(plan.lowerPriorityEntries == 1);
    CHECK(plan.creates.empty());
}

TEST_CASE("Planner: a source that does not supply ROMs never creates games")
{
    PlanFx fx(2);
    fx.snapshot.sources[1].useForRoms = false;
    fx.snapshot.sources[1].useForMetaData = true;
    fx.Entry(1, "./only-meta.sfc", "Only Meta");
    const ImportPlan plan = fx.Plan();
    CHECK(plan.creates.empty());
}

TEST_CASE("Planner: entries without a path are skipped, ar_sprg.zip is an ordinary set; an entry without a description only when the source says so")
{
    PlanFx fx;
    fx.Entry(0, "./namco51.zip", "Namco 51").description.clear();
    fx.Entry(0, "./ar_sprg.zip", "Super Pang");
    fx.Entry(0, "", "No Path");
    fx.Entry(0, "./scanned.sfc", "Scanned", true);
    const ImportPlan plan = fx.Plan();
    CHECK(plan.creates.size() == 3);
    CHECK(plan.skippedEntries == 1);
    REQUIRE(plan.fileTallies.size() == 1);
    CHECK(plan.fileTallies[0].reason == GameFileReason::Unsure);
    CHECK(plan.fileTallies[0].count == 1);

    PlanFx skip;
    skip.snapshot.sources[0].skipEntriesWithoutDescription = true;
    skip.Entry(0, "./namco51.zip", "Namco 51").description.clear();
    skip.Entry(0, "./scanned.sfc", "Scanned", true);
    const ImportPlan skipped = skip.Plan();
    REQUIRE(skipped.creates.size() == 1);
    CHECK(skipped.creates[0].values.name == "Scanned");
    CHECK(skipped.skippedEntries == 0);
    REQUIRE(skipped.fileTallies.size() == 1);
    CHECK(skipped.fileTallies[0].reason == GameFileReason::NoDescription);
    CHECK(skipped.fileTallies[0].names == std::vector<std::string>{"Namco 51"});
}

TEST_CASE("Planner: games found by a folder scan are named after the file")
{
    PlanFx fx;
    fx.Entry(0, "./Disc Game/Disc Game.cue", "Disc Game", true);
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 1);
    CHECK(plan.creates[0].values.romPath == "./Disc Game/Disc Game.cue");
    CHECK(plan.creates[0].values.name == "Disc Game");
}

TEST_CASE("Planner: two entries of one source with the same name and different ROM paths are two games")
{
    PlanFx fx;
    fx.Entry(0, "./Disc 1.sfc", "Twin Quest");
    fx.Entry(0, "./Disc 2.sfc", "Twin Quest");
    fx.Entry(0, "./Disc 2.sfc", "Twin Quest"); // the same ROM path again is the same game
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 2);
    CHECK(plan.creates[0].values.name == "Twin Quest");
    CHECK(plan.creates[1].values.name == "Twin Quest");
    CHECK(plan.lowerPriorityEntries == 1);
}

TEST_CASE("Planner: an entry without a name falls back to the file name")
{
    PlanFx fx;
    fx.Entry(0, "./Plain File.sfc", "");
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 1);
    CHECK(plan.creates[0].values.name == "Plain File");
}

TEST_CASE("Planner: included games no source lists are excluded, only in a system a source has")
{
    PlanFx fx;
    fx.snapshot.options.relinkByBaseName = false; // with it on, the excludes wait for the relink answers (tested below)
    auto& missing = fx.Game("Missing", "./missing.sfc");
    fx.Game("Already Off", "./off.sfc", false);
    fx.Game("Present", "./present.sfc");
    fx.Entry(0, "./present.sfc", "Present");
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.excludes.size() == 1);
    CHECK(plan.excludes[0].gameId == missing.id);
    CHECK(plan.excludes[0].reason.find("any ROM source") != std::string::npos);

    // A source without the system leaves its games alone.
    PlanFx none;
    none.data.lists[0][0].found = false;
    none.Game("Missing", "./missing.sfc");
    const ImportPlan nonePlan = none.Plan();
    CHECK(nonePlan.excludes.empty());
    CHECK(nonePlan.notes.size() == 1);
}

TEST_CASE("Planner: a game the user selected and the user's own fields are never overwritten")
{
    PlanFx fx;
    ImportGameSnapshot& game = fx.Game("Quest", "./quest.sfc", false);
    game.values.developer = "Typed By Hand";
    game.values.protectedFields = {"Developer", "Description"};
    game.values.description = "My own text";
    game.values.publisher = "Old Publisher";
    game.values.isFavorite = false;
    GameListEntry& entry = fx.Entry(0, "./quest.sfc", "Quest");
    entry.developer = "Source Developer";
    entry.description = "Source description";
    entry.publisher = "New Publisher";
    entry.isFavorite = true;
    entry.playCount = 9;
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    const ImportGameValues& values = plan.updates[0].newValues;
    CHECK(values.developer == "Typed By Hand");
    CHECK(values.description == "My own text");
    CHECK(values.publisher == "New Publisher");
    // Play state of the device is not copied into an existing game.
    CHECK_FALSE(values.isFavorite);
    CHECK(values.playCount == 0);
    // An excluded game stays excluded: the plan has no item that includes it.
    CHECK(plan.excludes.empty());
    CHECK_FALSE(Changes(plan.updates[0], "IsIncluded"));
}

TEST_CASE("Planner: only non-empty values of the entry overwrite")
{
    PlanFx fx;
    ImportGameSnapshot& game = fx.Game("Quest", "./quest.sfc");
    game.values.publisher = "Kept Publisher";
    game.values.rating = 0.5f;
    fx.Entry(0, "./quest.sfc", "Quest").developer = "Studio";
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    CHECK(plan.updates[0].newValues.publisher == "Kept Publisher");
    CHECK(plan.updates[0].newValues.rating == 0.5f);
    CHECK(plan.updates[0].newValues.developer == "Studio");
}

TEST_CASE("Planner: a new game takes the play state of the entry and a normalised release date")
{
    PlanFx fx;
    GameListEntry& entry = fx.Entry(0, "./quest.sfc", "Quest");
    entry.isFavorite = true;
    entry.playCount = 4;
    entry.lastPlayed = "20240102T030405";
    entry.releaseDate = "05/03/1994";
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 1);
    CHECK(plan.creates[0].values.isFavorite);
    CHECK(plan.creates[0].values.playCount == 4);
    CHECK(plan.creates[0].values.lastPlayed == "20240102T030405");
    CHECK(plan.creates[0].values.releaseDate == "19940305T000000");
}

TEST_CASE("Planner: media come from the first metadata source for each tag, with the source recorded")
{
    PlanFx fx(3);
    fx.snapshot.sources[0].useForRoms = true;
    fx.snapshot.sources[1].useForRoms = false;
    fx.snapshot.sources[1].useForMetaData = true;
    fx.snapshot.sources[2].useForRoms = false;
    fx.snapshot.sources[2].useForMetaData = true;
    fx.Entry(0, "./quest.sfc", "Quest");
    fx.data.lists[0][1].media["./quest.sfc"] = {{"image", "./media/images/q.png"}, {"video", "./videos/q.mp4"}};
    fx.data.lists[0][2].media["./quest.sfc"] = {{"image", "./other/q.png"}, {"controlpanel", "./cp/q.png"}, {"manual", "manuals/q.pdf"}};
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.creates.size() == 1);
    const ImportGameValues& v = plan.creates[0].values;
    CHECK(v.media[0] == "./media/images/q.png");
    CHECK(v.sourceForMedia[0] == UniqueId(2));
    CHECK(v.media[13] == "./videos/q.mp4");
    CHECK(v.sourceForMedia[13] == UniqueId(2));
    CHECK(v.media[14] == "manuals/q.pdf");
    CHECK(v.sourceForMedia[14] == UniqueId(3));
    REQUIRE(v.customMedia.size() == 1);
    CHECK(v.customMedia.at("controlpanel") == "./cp/q.png");
}

TEST_CASE("Planner: a metadata-only source gives no media to a game it does not list")
{
    PlanFx fx(2);
    fx.snapshot.sources[1].useForRoms = false;
    fx.snapshot.sources[1].useForMetaData = true;
    ImportGameSnapshot& game = fx.Game("Quest", "./quest.sfc");
    game.values.media[0] = "./old.png";
    game.values.sourceForMedia[0] = UniqueId(2);
    fx.Entry(0, "./quest.sfc", "Quest");
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    // As in the old import, the media are forgotten and resolved again; nothing is found.
    CHECK(plan.updates[0].newValues.media[0].empty());
    CHECK(plan.updates[0].newValues.sourceForMedia[0].IsNull());
    CHECK(Changes(plan.updates[0], "ImagePath"));
    CHECK(Changes(plan.updates[0], "SourceForImagePath"));
}

TEST_CASE("Planner: Import New Games only adds")
{
    PlanFx fx(1, ImportCommandKind::ImportNewGames);
    fx.Game("Existing", "./existing.sfc");
    fx.Game("Gone", "./gone.sfc");
    fx.Entry(0, "./existing.sfc", "Existing").developer = "Studio";
    fx.Entry(0, "./fresh.sfc", "Fresh");
    const ImportPlan plan = fx.Plan();
    CHECK(plan.updates.empty());
    CHECK(plan.excludes.empty());
    REQUIRE(plan.creates.size() == 1);
    CHECK(plan.creates[0].values.name == "Fresh");
    CHECK(plan.matched == 1);
}

TEST_CASE("Planner: Prune Missing Games excludes by ROM path only, and needs a source that has the system")
{
    PlanFx fx(1, ImportCommandKind::PruneMissingGames);
    auto& gone = fx.Game("Gone", "./gone.sfc");
    fx.Game("Kept", "./kept.sfc");
    fx.Game("Off", "./off.sfc", false);
    // A listed entry counts as known even when the import would skip it (no description).
    fx.Entry(0, "./kept.sfc", "Kept").description.clear();
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.excludes.size() == 1);
    CHECK(plan.excludes[0].gameId == gone.id);
    CHECK(plan.creates.empty());
    CHECK(plan.updates.empty());

    PlanFx none(1, ImportCommandKind::PruneMissingGames);
    none.data.lists[0][0].found = false;
    none.Game("Gone", "./gone.sfc");
    CHECK(none.Plan().excludes.empty());
}

TEST_CASE("Planner: Import Game IDs sets only the id, first source wins")
{
    PlanFx fx(2, ImportCommandKind::ImportGameIds);
    auto& a = fx.Game("A", "./a.sfc");
    auto& b = fx.Game("B", "./b.sfc");
    b.values.gameId = 5;
    fx.Game("C", "./c.sfc");
    fx.Entry(0, "./a.sfc", "A").gameId = 11;
    fx.Entry(1, "./a.sfc", "A").gameId = 99;
    fx.Entry(0, "./b.sfc", "B").gameId = 5;
    fx.Entry(1, "./nobody.sfc", "Nobody").gameId = 7;
    const ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    CHECK(plan.updates[0].gameId == a.id);
    CHECK(plan.updates[0].newValues.gameId == 11);
    REQUIRE(plan.updates[0].changes.size() == 1);
    CHECK(plan.updates[0].changes[0].property == "GameId");
    CHECK(plan.idsSet == 1);
    CHECK(plan.idsUnmatched == 1);
}

TEST_CASE("Planner: Update Metadata resolves media of included games, or of the selected ones")
{
    PlanFx fx(2, ImportCommandKind::UpdateMetadata);
    fx.snapshot.sources[0].useForRoms = false;
    fx.snapshot.sources[0].useForMetaData = true;
    auto& on = fx.Game("On", "./on.sfc");
    fx.Game("Off", "./off.sfc", false);
    fx.data.lists[0][0].media["./on.sfc"] = {{"image", "./i.png"}};
    fx.data.lists[0][0].media["./off.sfc"] = {{"image", "./j.png"}};
    ImportPlan plan = fx.Plan();
    REQUIRE(plan.updates.size() == 1);
    CHECK(plan.updates[0].gameId == on.id);
    CHECK(plan.gamesLooked == 1);
    CHECK(plan.updates[0].newValues.media[0] == "./i.png");

    fx.snapshot.onlySelectedGames = true;
    plan = fx.Plan();
    CHECK(plan.updates.size() == 2);

    PlanFx noSource(1, ImportCommandKind::UpdateMetadata);
    noSource.Game("On", "./on.sfc");
    const ImportPlan nothing = noSource.Plan();
    CHECK(nothing.updates.empty());
    CHECK(nothing.notes.size() == 1);
}

TEST_CASE("Planner: Import Data without a ROM source plans nothing and says why")
{
    PlanFx fx;
    fx.snapshot.sources[0].useForRoms = false;
    fx.Game("Quest", "./quest.sfc");
    const ImportPlan plan = fx.Plan();
    CHECK(plan.IsEmpty());
    CHECK(plan.notes.size() == 1);
}

TEST_CASE("Planner: games no source lists are looked up under another extension, then relinked or excluded")
{
    PlanFx fx;
    auto& moved = fx.Game("Moved", "./moved.pbp");
    auto& gone = fx.Game("Gone", "./gone.sfc");
    fx.Entry(0, "./other.sfc", "Other");
    ImportPlan first = fx.Plan();
    REQUIRE(first.NeedsRelinkAnswers());
    CHECK(first.relinkQueries[0].size() == 2);
    CHECK(first.excludes.empty()); // not decided until the answers are in

    std::vector<std::vector<ImportRelinkAnswer>> answers(1);
    answers[0].push_back({moved.id, 0, "./moved.chd"});
    const ImportPlan second = ImportPlanner::Plan(fx.snapshot, fx.data, &answers);
    REQUIRE(second.excludes.size() == 1);
    CHECK(second.excludes[0].gameId == gone.id);
    const ImportGameUpdate* update = UpdateOf(second, moved.id);
    REQUIRE(update != nullptr);
    CHECK(update->newValues.romPath == "./moved.chd");
    CHECK(update->newValues.sourceForRom == UniqueId(1));
    CHECK(second.relinked == 1);

    fx.snapshot.options.relinkByBaseName = false;
    const ImportPlan off = fx.Plan();
    CHECK_FALSE(off.NeedsRelinkAnswers());
    CHECK(off.excludes.size() == 2);
}

TEST_CASE("Planner: the plan of an unchanged project is empty")
{
    PlanFx fx;
    ImportGameSnapshot& game = fx.Game("Quest", "./quest.sfc");
    game.values.sourceForRom = UniqueId(1);
    game.values.description = "described";
    fx.Entry(0, "./quest.sfc", "Quest");
    fx.data.lists[0][0].entries[0].entry.description = "described";
    const ImportPlan plan = fx.Plan();
    CHECK(plan.IsEmpty());
    CHECK(plan.matched == 1);
}

namespace
{

const ImportGameCreate* CreateOf(const ImportPlan& plan, const std::string& romPath)
{
    for (const ImportGameCreate& create : plan.creates)
    {
        if (create.values.romPath == romPath)
            return &create;
    }
    return nullptr;
}

// Every id, the hash and the name that an entry or game can be matched by.
template <class T>
void GiveIdentity(T& target)
{
    target.screenScraperId = 77;
    target.gameId = 88;
    target.cheevosHash = "abcdef0123456789abcdef0123456789";
}

} // namespace

TEST_CASE("Planner: extra games are additions; name, ids and hash of an original do not match them, whatever the priority")
{
    for (const std::size_t extra : {0u, 1u})
    {
        CAPTURE(extra);
        const std::size_t ordinary = 1 - extra;
        PlanFx fx(2);
        fx.snapshot.sources[extra].newGamesNotIncluded = true;
        // The original is in the project; the hack has its name, ids and hash under another path.
        auto& original = fx.Game("Quest", "./quest.sfc");
        GiveIdentity(original.values);
        fx.Entry(ordinary, "./quest.sfc", "Quest").developer = "Original Studio";
        GameListEntry& hack = fx.Entry(extra, "./quest hack.sfc", "Quest");
        GiveIdentity(hack);
        hack.developer = "Hack Studio";

        const ImportPlan plan = fx.Plan();
        REQUIRE(plan.creates.size() == 1);
        CHECK(plan.creates[0].values.romPath == "./quest hack.sfc");
        CHECK(plan.creates[0].values.sourceForRom == fx.snapshot.sources[extra].id);
        CHECK_FALSE(plan.creates[0].isIncluded);
        CHECK(plan.lowerPriorityEntries == 0);
        CHECK(plan.excludes.empty());
        REQUIRE(UpdateOf(plan, original.id) != nullptr);
        CHECK(UpdateOf(plan, original.id)->newValues.developer == "Original Studio");
        CHECK(UpdateOf(plan, original.id)->newValues.romPath == "./quest.sfc");
    }
}

TEST_CASE("Planner: in an empty project neither the hack nor the original swallows the other, whatever the priority")
{
    for (const std::size_t extra : {0u, 1u})
    {
        CAPTURE(extra);
        PlanFx fx(2);
        fx.snapshot.sources[extra].newGamesNotIncluded = true;
        GiveIdentity(fx.Entry(1 - extra, "./quest.sfc", "Quest"));
        GiveIdentity(fx.Entry(extra, "./quest hack.sfc", "Quest"));
        const ImportPlan plan = fx.Plan();
        REQUIRE(plan.creates.size() == 2);
        CHECK(CreateOf(plan, "./quest.sfc")->isIncluded);
        CHECK_FALSE(CreateOf(plan, "./quest hack.sfc")->isIncluded);
    }
}

TEST_CASE("Planner: the same ROM path in both sources is one game of the source that comes first")
{
    for (const std::size_t extra : {0u, 1u})
    {
        CAPTURE(extra);
        PlanFx fx(2);
        fx.snapshot.sources[extra].newGamesNotIncluded = true;
        fx.Entry(0, "./quest.sfc", "Quest");
        fx.Entry(1, "./quest.sfc", "Quest Again");
        const ImportPlan plan = fx.Plan();
        REQUIRE(plan.creates.size() == 1);
        CHECK(plan.creates[0].values.sourceForRom == UniqueId(1));
        CHECK(plan.creates[0].isIncluded == (extra == 1));
        CHECK(plan.lowerPriorityEntries == 1);
    }
}

TEST_CASE("Planner: a game claimed by an extra source by its path is not matched by name afterwards, one claimed back is")
{
    {
        PlanFx fx(2);
        fx.snapshot.sources[0].newGamesNotIncluded = true;
        auto& game = fx.Game("Quest", "./quest.sfc");
        game.values.sourceForRom = UniqueId(2);
        fx.Entry(0, "./quest.sfc", "Quest");
        fx.Entry(1, "./quest (rev 1).sfc", "Quest");
        const ImportPlan plan = fx.Plan();
        REQUIRE(UpdateOf(plan, game.id) != nullptr);
        CHECK(UpdateOf(plan, game.id)->newValues.sourceForRom == UniqueId(1));
        CHECK(UpdateOf(plan, game.id)->newValues.romPath == "./quest.sfc");
        CHECK(plan.excludes.empty()); // it keeps IsIncluded
        REQUIRE(plan.creates.size() == 1);
        CHECK(plan.creates[0].isIncluded);
    }
    {
        // An extra game that an ordinary source takes over by its path is an ordinary one: a later source finds it by name.
        PlanFx fx(3);
        fx.snapshot.sources[2].newGamesNotIncluded = true;
        auto& game = fx.Game("Quest", "./quest.sfc");
        game.values.sourceForRom = UniqueId(3);
        fx.Entry(0, "./quest.sfc", "Quest");
        fx.Entry(1, "./quest-b.sfc", "Quest");
        const ImportPlan plan = fx.Plan();
        CHECK(plan.creates.empty());
        CHECK(plan.lowerPriorityEntries == 1);
    }
}

TEST_CASE("Planner: an ordinary source neither moves an extra game by its name nor asks for it under another extension")
{
    PlanFx fx(2);
    fx.snapshot.sources[1].newGamesNotIncluded = true;
    auto& hack = fx.Game("Quest", "./quest hack.sfc");
    hack.values.sourceForRom = UniqueId(2);
    auto& lost = fx.Game("Racer", "./racer.sfc");
    // Only the original is left: the hack's file is gone.
    fx.Entry(0, "./quest.sfc", "Quest");
    fx.Entry(1, "./other hack.sfc", "Other Hack");
    const ImportPlan plan = fx.Plan();
    CHECK(UpdateOf(plan, hack.id) == nullptr);
    CHECK(CreateOf(plan, "./quest.sfc") != nullptr);
    REQUIRE(plan.relinkQueries[0].size() == 1);
    CHECK(plan.relinkQueries[0][0].gameId == lost.id);
}

TEST_CASE("Planner: a game whose source is gone, and one of a source whose setting is off, are ordinary games")
{
    PlanFx fx(2);
    auto& orphan = fx.Game("Quest", "./old.sfc");
    orphan.values.sourceForRom = UniqueId(999);
    auto& former = fx.Game("Racer", "./old racer.sfc");
    former.values.sourceForRom = UniqueId(2);
    fx.Entry(0, "./quest.sfc", "Quest");
    fx.Entry(0, "./racer.sfc", "Racer");
    const ImportPlan plan = fx.Plan();
    CHECK(plan.creates.empty());
    REQUIRE(UpdateOf(plan, orphan.id) != nullptr);
    CHECK(UpdateOf(plan, orphan.id)->newValues.romPath == "./quest.sfc");
    REQUIRE(UpdateOf(plan, former.id) != nullptr);
    CHECK(UpdateOf(plan, former.id)->newValues.romPath == "./racer.sfc");
}

TEST_CASE("Planner: a missing game is excluded only when a source of its kind has the system")
{
    for (const ImportCommandKind kind : {ImportCommandKind::ImportData, ImportCommandKind::PruneMissingGames})
    {
        CAPTURE(static_cast<int>(kind));
        for (const bool extraHasSystem : {false, true})
        {
            CAPTURE(extraHasSystem);
            PlanFx fx(2, kind);
            fx.snapshot.sources[1].newGamesNotIncluded = true;
            auto& original = fx.Game("Quest", "./quest.sfc");
            original.values.sourceForRom = UniqueId(1);
            auto& hack = fx.Game("Quest Hack", "./quest hack.sfc");
            hack.values.sourceForRom = UniqueId(2);
            // One kind of source has the system and lists neither game.
            fx.data.lists[0][extraHasSystem ? 0 : 1].found = false;
            fx.Entry(extraHasSystem ? 1 : 0, "./else.sfc", "Else");
            ImportPlan plan = fx.Plan();
            if (plan.NeedsRelinkAnswers())
            {
                const std::vector<std::vector<ImportRelinkAnswer>> none(1);
                plan = ImportPlanner::Plan(fx.snapshot, fx.data, &none);
            }
            REQUIRE(plan.excludes.size() == 1);
            CHECK(plan.excludes[0].gameId == (extraHasSystem ? hack.id : original.id));
            CHECK(std::ranges::any_of(plan.notes, [](const std::string& note) { return note.find("left as they are") != std::string::npos; }));
        }
    }
}

TEST_CASE("Planner: Import New Games adds extra games not included and leaves existing ones alone")
{
    PlanFx fx(2, ImportCommandKind::ImportNewGames);
    fx.snapshot.sources[1].newGamesNotIncluded = true;
    fx.Game("Quest", "./quest.sfc");
    fx.Entry(0, "./quest.sfc", "Quest");
    fx.Entry(1, "./quest hack.sfc", "Quest");
    const ImportPlan plan = fx.Plan();
    CHECK(plan.updates.empty());
    REQUIRE(plan.creates.size() == 1);
    CHECK_FALSE(plan.creates[0].isIncluded);
}
