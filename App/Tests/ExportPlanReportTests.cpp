// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <string>

#include "Export/ExportPlanReport.h"

using namespace RetroManager;

namespace
{

ExportRunPlanItem Item(const std::string& path, ExportAction action, ExportFileRole role, std::uint64_t size)
{
    ExportRunPlanItem item;
    item.path = path;
    item.action = action;
    item.role = role;
    item.size = size;
    return item;
}

const ExportPlanRow* FindRow(const ExportPlanReport& report, ExportPlanRowAction action)
{
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.action == action)
            return &row;
    }
    return nullptr;
}

bool HasLine(const ExportPlanReport& report, const std::string& part)
{
    for (const std::string& line : report.lines)
    {
        if (line.find(part) != std::string::npos)
            return true;
    }
    return false;
}

ExportRunPlan MadeUpPlan()
{
    ExportRunPlan plan;
    plan.destinationName = "Staging";
    plan.root = "D:/Example/device";
    plan.items.push_back(Item("roms/snes/a.sfc", ExportAction::Add, ExportFileRole::Rom, 1024));
    plan.items.push_back(Item("roms/snes/b.sfc", ExportAction::Add, ExportFileRole::Rom, 2048));
    plan.items.push_back(Item("roms/snes/c.sfc", ExportAction::Replace, ExportFileRole::Rom, 4096));
    plan.items.push_back(Item("roms/snes/d.sfc", ExportAction::Keep, ExportFileRole::Rom, 10));
    plan.items.push_back(Item("roms/snes/media/x.png", ExportAction::Add, ExportFileRole::Media, 512));
    plan.items.push_back(Item("bios/example.bin", ExportAction::Add, ExportFileRole::Bios, 256));
    plan.items.push_back(Item("bios/old.bin", ExportAction::Remove, ExportFileRole::Bios, 128));
    plan.added = 4;
    plan.replaced = 1;
    plan.removed = 1;
    plan.kept = 1;
    plan.bytesToCopy = 1024 + 2048 + 4096 + 512 + 256;
    plan.bytesToRemove = 128;
    ExportGameListWork list;
    list.action = ExportAction::Replace;
    list.entriesAdded = 2;
    list.entriesUpdated = 1;
    plan.gameLists.push_back(list);
    return plan;
}

} // namespace

TEST_CASE("the report counts files by area and shows the game lists, the space and the removals")
{
    const ExportPlanReport report = ExportPlanReport::Build(MadeUpPlan(), 100ull * 1024 * 1024);
    CHECK(report.title == "Export Data to 'Staging'");
    CHECK(HasLine(report, "Destination: Staging"));
    CHECK(HasLine(report, "Folder: D:/Example/device"));
    CHECK(HasLine(report, "ROMs and ROM sets: add 2 (3.0 KB), replace 1 (4.0 KB), remove 0 (0 B), keep 1"));
    CHECK(HasLine(report, "Media: add 1 ("));
    CHECK(HasLine(report, "BIOS files: add 1 ("));
    CHECK(HasLine(report, "remove 1 ("));
    CHECK(HasLine(report, "Game lists: write 1 (entries: 2 added, 1 updated, 0 removed), keep 0"));
    CHECK(HasLine(report, "free at the destination: 100.0 MB"));
    CHECK(HasLine(report, "1 file(s) written by an earlier export are no longer wanted and will be removed"));
    CHECK(report.removesFiles);
    CHECK_FALSE(report.nothingToDo);
    CHECK_FALSE(report.doesNotFit);
    CHECK(report.CancelIsDefault());
}

TEST_CASE("the report warns when the files do not fit and has Cancel as the default")
{
    ExportRunPlan plan = MadeUpPlan();
    plan.removed = 0;
    plan.items.pop_back();
    const ExportPlanReport report = ExportPlanReport::Build(plan, 1024);
    CHECK(report.doesNotFit);
    CHECK(HasLine(report, "WARNING: the files to write"));
    CHECK(report.CancelIsDefault());
    // unknown free space: no warning
    const ExportPlanReport unknown = ExportPlanReport::Build(plan, std::nullopt);
    CHECK_FALSE(unknown.doesNotFit);
    CHECK_FALSE(unknown.CancelIsDefault());
    CHECK_FALSE(HasLine(unknown, "free at the destination"));
}

TEST_CASE("an empty plan has nothing to do; notes and missing files do not make Cancel the default, conflicts and unreadable sources do")
{
    ExportRunPlan empty;
    empty.destinationName = "Staging";
    const ExportPlanReport nothing = ExportPlanReport::Build(empty, std::nullopt);
    CHECK(nothing.nothingToDo);
    CHECK(HasLine(nothing, "Nothing to do"));

    ExportRunPlan plan = MadeUpPlan();
    plan.removed = 0;
    ExportProblem note;
    note.kind = ExportProblemKind::Note;
    note.message = "no BIOS list entry for 1 system(s): snes";
    ExportProblem missing;
    missing.kind = ExportProblemKind::MissingInSource;
    missing.system = "snes";
    missing.path = "roms/snes/media/y.png";
    missing.message = "not in any source";
    plan.problems = {note, missing};
    ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.noteCount == 1);
    CHECK(report.problemCount == 1);
    CHECK(report.ProblemCount() == 1);
    const ExportPlanRow* missingRow = FindRow(report, ExportPlanRowAction::Problem);
    REQUIRE(missingRow != nullptr);
    CHECK(missingRow->kind == "not in a source");
    CHECK(missingRow->system == "snes");
    CHECK(missingRow->path == "roms/snes/media/y.png");
    CHECK_FALSE(report.hasSeriousProblems);
    CHECK_FALSE(report.CancelIsDefault());

    ExportProblem conflict;
    conflict.kind = ExportProblemKind::Conflict;
    conflict.path = "roms/snes/a.sfc";
    conflict.message = "already there";
    plan.problems.push_back(conflict);
    report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.hasSeriousProblems);
    CHECK(report.CancelIsDefault());
}

TEST_CASE("the free space of an existing folder can be asked, a missing one gives nothing")
{
    CHECK(ExportPlanReport::FreeSpaceAt(std::filesystem::temp_directory_path()).has_value());
    CHECK_FALSE(ExportPlanReport::FreeSpaceAt(std::filesystem::temp_directory_path() / "no_such_folder_for_the_test").has_value());
}

namespace
{

ExportRunPlanItem Owned(const std::string& path, ExportAction action, ExportFileRole role, const std::string& system, const std::string& game, std::uint64_t size = 100)
{
    ExportRunPlanItem item = Item(path, action, role, size);
    item.system = system;
    item.game = game;
    item.reason = action == ExportAction::Remove ? "no longer wanted" : "new";
    return item;
}

ExportRunPlan PlanOf(std::vector<ExportRunPlanItem> items)
{
    ExportRunPlan plan;
    plan.destinationName = "Staging";
    plan.root = "D:/Example/device";
    for (ExportRunPlanItem& item : items)
    {
        switch (item.action)
        {
        case ExportAction::Add:
            ++plan.added;
            plan.bytesToCopy += item.size;
            break;
        case ExportAction::Replace:
            ++plan.replaced;
            plan.bytesToCopy += item.size;
            break;
        case ExportAction::Remove:
            ++plan.removed;
            plan.bytesToRemove += item.size;
            break;
        case ExportAction::Keep:
            ++plan.kept;
            break;
        case ExportAction::Conflict:
            ++plan.conflicts;
            break;
        case ExportAction::Forget:
            ++plan.forgotten;
            break;
        }
        plan.items.push_back(std::move(item));
    }
    return plan;
}

ExportProblem NoteOf(const std::string& text)
{
    ExportProblem note;
    note.kind = ExportProblemKind::Note;
    note.message = text;
    return note;
}

} // namespace

TEST_CASE("a plan with exactly one removal shows exactly one Remove row that names the system and the game, and no problem")
{
    ExportRunPlan plan = PlanOf({Owned("roms/snes/Example Quest.sfc", ExportAction::Remove, ExportFileRole::Rom, "snes", "Example Quest", 4096),
                                 Owned("roms/snes/Other.sfc", ExportAction::Keep, ExportFileRole::Rom, "snes", "Other")});
    plan.problems.push_back(NoteOf("no BIOS list entry for 1 system(s): snes"));
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.removeCount == 1);
    CHECK(report.removeCount == plan.removed);
    REQUIRE(report.rows.size() == 2);
    const ExportPlanRow& row = report.rows[0];
    CHECK(row.action == ExportPlanRowAction::Remove);
    CHECK(row.kind == "ROM");
    CHECK(row.system == "snes");
    CHECK(row.game == "Example Quest");
    CHECK(row.path == "roms/snes/Example Quest.sfc");
    CHECK(row.hasSize);
    CHECK(row.size == 4096);
    CHECK(row.detail == "no longer wanted");
    // the note is a row of its own, last, and not a problem
    CHECK(report.rows[1].action == ExportPlanRowAction::Note);
    CHECK(report.ProblemCount() == 0);
    CHECK(report.ProblemsHeadline() == "No problems; 1 note(s) at the end of the list");
    CHECK(report.removesFiles);
    CHECK(report.CancelIsDefault());
    CHECK(HasLine(report, "1 file(s) written by an earlier export are no longer wanted and will be removed"));
}

TEST_CASE("notes are not problems: they are not counted and never make Cancel the default")
{
    ExportRunPlan plan = PlanOf({Owned("roms/snes/a.sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "A")});
    plan.problems = {NoteOf("one"), NoteOf("two")};
    ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.noteCount == 2);
    CHECK(report.ProblemCount() == 0);
    CHECK_FALSE(report.hasSeriousProblems);
    CHECK_FALSE(report.CancelIsDefault());
    CHECK(report.ProblemsHeadline().starts_with("No problems"));

    // a file in the way is a problem (counted once: its row comes from the plan's item, not from the problem the planner also records)
    plan.items.push_back(Owned("roms/snes/b.sfc", ExportAction::Conflict, ExportFileRole::Rom, "snes", "B"));
    plan.conflicts = 1;
    ExportProblem conflict;
    conflict.kind = ExportProblemKind::Conflict;
    conflict.path = "roms/snes/b.sfc";
    conflict.message = "already there";
    plan.problems.push_back(conflict);
    ExportProblem missing;
    missing.kind = ExportProblemKind::MissingInSource;
    missing.path = "roms/snes/media/c.png";
    missing.message = "the image of 'C' is not in any source";
    plan.problems.push_back(missing);
    report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.conflictCount == 1);
    CHECK(report.problemCount == 1);
    CHECK(report.noteCount == 2);
    CHECK(report.ProblemCount() == 2);
    CHECK(report.ProblemsHeadline() == "Problems and files in the way (2); 2 note(s) at the end of the list");
    CHECK(report.CancelIsDefault());
}

TEST_CASE("the counts of the report equal the rows of the list, and the rows are ordered: remove, replace, conflict, problem, add, note")
{
    ExportRunPlan plan = PlanOf({Owned("roms/snes/z.sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "Zed"),
                                 Owned("roms/gba/a.gba", ExportAction::Add, ExportFileRole::Rom, "gba", "Ace"),
                                 Owned("roms/snes/b.sfc", ExportAction::Replace, ExportFileRole::Rom, "snes", "Bee"),
                                 Owned("roms/snes/old2.sfc", ExportAction::Remove, ExportFileRole::Rom, "snes", "Old Two"),
                                 Owned("roms/snes/old1.sfc", ExportAction::Remove, ExportFileRole::Rom, "snes", "Old One"),
                                 Owned("roms/snes/k.sfc", ExportAction::Keep, ExportFileRole::Rom, "snes", "Keeper"),
                                 Owned("roms/snes/x.sfc", ExportAction::Conflict, ExportFileRole::Rom, "snes", "Ex"),
                                 Owned("roms/snes/media/gone.png", ExportAction::Forget, ExportFileRole::Media, "snes", "Gone")});
    plan.problems.push_back(NoteOf("a note"));
    ExportProblem missing;
    missing.kind = ExportProblemKind::MissingInSource;
    missing.system = "snes";
    missing.message = "missing";
    plan.problems.push_back(missing);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.removeCount == plan.removed);
    CHECK(report.replaceCount == plan.replaced);
    CHECK(report.addCount == plan.added);
    CHECK(report.conflictCount == plan.conflicts);
    // kept files and forgotten records have no row
    REQUIRE(report.rows.size() == 8);
    const ExportPlanRowAction order[] = {ExportPlanRowAction::Remove,   ExportPlanRowAction::Remove, ExportPlanRowAction::Replace, ExportPlanRowAction::Conflict,
                                         ExportPlanRowAction::Problem, ExportPlanRowAction::Add,    ExportPlanRowAction::Add,     ExportPlanRowAction::Note};
    for (std::size_t i = 0; i < 8; ++i)
        CHECK(report.rows[i].action == order[i]);
    // within a group by system, game and path
    CHECK(report.rows[0].game == "Old One");
    CHECK(report.rows[1].game == "Old Two");
    CHECK(report.rows[5].system == "gba");
    CHECK(report.rows[6].system == "snes");
}

TEST_CASE("a record without a system or game falls back to the system of the path and an empty game")
{
    const ExportRunPlan plan = PlanOf({Owned("roms/snes/Old Game.sfc", ExportAction::Remove, ExportFileRole::Rom, "", ""),
                                       Owned("bios/example.bin", ExportAction::Remove, ExportFileRole::Bios, "", "")});
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    REQUIRE(report.rows.size() == 2);
    // the row of a system comes before the one that belongs to none
    CHECK(report.rows[0].system == "snes");
    CHECK(report.rows[0].game.empty());
    CHECK(report.rows[1].path == "bios/example.bin");
    CHECK(report.rows[1].system.empty());
    CHECK(report.rows[1].kind == "BIOS");
}

TEST_CASE("game lists to write are rows; a list that is kept is not")
{
    ExportRunPlan plan = PlanOf({});
    ExportGameListWork added;
    added.system = "snes";
    added.path = "roms/snes/gamelist.xml";
    added.action = ExportAction::Add;
    added.text = "<gameList/>";
    added.entriesAdded = 3;
    plan.gameLists.push_back(added);
    ExportGameListWork replaced;
    replaced.system = "gba";
    replaced.path = "roms/gba/gamelist.xml";
    replaced.action = ExportAction::Replace;
    replaced.backupPath = "roms/gba/gamelist.xml.retromanager.bak";
    replaced.entriesUpdated = 2;
    replaced.entriesRemoved = 1;
    plan.gameLists.push_back(replaced);
    ExportGameListWork kept;
    kept.system = "ps2";
    kept.path = "roms/ps2/gamelist.xml";
    plan.gameLists.push_back(kept);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    REQUIRE(report.rows.size() == 2);
    CHECK(report.rows[0].action == ExportPlanRowAction::Replace);
    CHECK(report.rows[0].kind == "game list");
    CHECK(report.rows[0].system == "gba");
    CHECK(report.rows[0].detail.find("entries: 0 added, 2 updated, 1 removed") != std::string::npos);
    CHECK(report.rows[0].detail.find("gamelist.xml.retromanager.bak") != std::string::npos);
    CHECK(report.rows[1].action == ExportPlanRowAction::Add);
    CHECK(report.rows[1].detail.find("entries: 3 added") != std::string::npos);
}

TEST_CASE("up to 25 additions are listed one by one; more are shown as totals per system, one for media and one for BIOS files")
{
    std::vector<ExportRunPlanItem> items;
    for (int i = 0; i < 25; ++i)
        items.push_back(Owned("roms/snes/g" + std::to_string(100 + i) + ".sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "Game " + std::to_string(i), 10));
    ExportRunPlan plan = PlanOf(items);
    ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK_FALSE(report.addsSummarized);
    CHECK(report.rows.size() == 25);
    CHECK(report.addCount == 25);

    // one more: totals
    plan.items.push_back(Owned("roms/gba/a.gba", ExportAction::Add, ExportFileRole::Rom, "gba", "Ace", 1000));
    plan.items.push_back(Owned("roms/gba/media/a.png", ExportAction::Add, ExportFileRole::Media, "gba", "Ace", 5));
    plan.items.push_back(Owned("roms/snes/media/b.png", ExportAction::Add, ExportFileRole::Media, "snes", "Game 1", 7));
    plan.items.push_back(Owned("bios/example.bin", ExportAction::Add, ExportFileRole::Bios, "snes", "", 20));
    plan.added = 29;
    plan.items.push_back(Owned("roms/snes/old.sfc", ExportAction::Remove, ExportFileRole::Rom, "snes", "Old"));
    plan.removed = 1;
    report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.addsSummarized);
    CHECK(report.addCount == plan.added);
    REQUIRE(report.rows.size() == 1 + 4);
    CHECK(report.rows[0].action == ExportPlanRowAction::Remove);
    std::size_t total = 0;
    for (std::size_t i = 1; i < report.rows.size(); ++i)
    {
        const ExportPlanRow& row = report.rows[i];
        CHECK(row.action == ExportPlanRowAction::Add);
        CHECK(row.game.empty());
        CHECK(row.path == std::to_string(row.count) + " files");
        total += row.count;
    }
    CHECK(total == 29);
    CHECK(report.rows[1].kind == "ROMs");
    CHECK(report.rows[1].system == "gba");
    CHECK(report.rows[1].count == 1);
    CHECK(report.rows[2].kind == "ROMs");
    CHECK(report.rows[2].system == "snes");
    CHECK(report.rows[2].count == 25);
    CHECK(report.rows[2].size == 250);
    CHECK(report.rows[3].kind == "BIOS");
    CHECK(report.rows[4].kind == "media");
    CHECK(report.rows[4].count == 2);
}

TEST_CASE("more removals, replacements and problems than the limit: the first are rows, the rest are counted and kept for the Output panel")
{
    std::vector<ExportRunPlanItem> items;
    for (int i = 0; i < 12; ++i)
        items.push_back(Owned("roms/snes/old" + std::to_string(100 + i) + ".sfc", ExportAction::Remove, ExportFileRole::Rom, "snes", "Old " + std::to_string(i)));
    items.push_back(Owned("roms/snes/new.sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "New"));
    ExportRunPlan plan = PlanOf(std::move(items));
    plan.problems.push_back(NoteOf("a note"));
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt, 5);
    CHECK(report.removeCount == 12);
    CHECK(report.hiddenRows.size() == 7);
    CHECK(report.rows.size() == 5 + 1 + 1);
    CHECK(report.HiddenRowsText().starts_with("and 7 more"));
    const std::vector<std::string> lines = report.HiddenRowLines();
    REQUIRE(lines.size() == 7);
    CHECK(lines[0].find("Remove: roms/snes/old1") != std::string::npos);
    // the additions and the notes are never cut
    CHECK(report.rows[5].action == ExportPlanRowAction::Add);
    CHECK(report.rows[6].action == ExportPlanRowAction::Note);
    // within the limit nothing is hidden
    CHECK(ExportPlanReport::Build(plan, std::nullopt, 12).hiddenRows.empty());
}

TEST_CASE("a missing BIOS is a serious problem that names its system and game; a BIOS setup warning counts as a problem but does not make Cancel the default")
{
    ExportRunPlan plan = PlanOf({Owned("roms/snes/a.sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "A")});
    ExportProblem setup;
    setup.kind = ExportProblemKind::BiosSetup;
    setup.message = "MameListXmlPath is not set";
    plan.problems.push_back(setup);
    ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.problemCount == 1);
    CHECK(report.ProblemCount() == 1);
    bool setupRow = false;
    for (const ExportPlanRow& row : report.rows)
        setupRow = setupRow || (row.kind == "BIOS setup" && row.action == ExportPlanRowAction::Problem);
    CHECK(setupRow);
    CHECK_FALSE(report.CancelIsDefault());

    ExportProblem missing;
    missing.kind = ExportProblemKind::MissingBios;
    missing.system = "mame";
    missing.game = "Example Clone";
    missing.message = "the arcade dependency set 'devrom' is in no source (needed by 3 game(s), the first is shown)";
    plan.problems.push_back(missing);
    report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.ProblemCount() == 2);
    CHECK(report.CancelIsDefault());
    bool found = false;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.kind == "Missing BIOS")
        {
            found = true;
            CHECK(row.action == ExportPlanRowAction::Problem);
            CHECK(row.system == "mame");
            CHECK(row.game == "Example Clone");
        }
    }
    CHECK(found);
}

TEST_CASE("building the report for 50,000 additions and 50,000 removals [perf]")
{
    std::vector<ExportRunPlanItem> items;
    items.reserve(100000);
    for (int i = 0; i < 50000; ++i)
    {
        items.push_back(Owned("roms/snes/media/images/Example Game Number " + std::to_string(i) + "-image.png", ExportAction::Add, ExportFileRole::Media, "snes",
                              "Example Game Number " + std::to_string(i)));
        items.push_back(Owned("roms/snes/media/videos/Example Game Number " + std::to_string(i) + "-video.mp4", ExportAction::Remove, ExportFileRole::Media, "snes",
                              "Example Game Number " + std::to_string(i)));
    }
    const ExportRunPlan plan = PlanOf(std::move(items));
    const auto start = std::chrono::steady_clock::now();
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    const double built = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("ExportPlanReport::Build, 50000 additions and 50000 removals: %.3f s\n", built);
    CHECK(report.addCount == 50000);
    CHECK(report.rows.size() == ExportPlanReport::DefaultChangeLimit + 1);
    CHECK(report.hiddenRows.size() == 50000 - ExportPlanReport::DefaultChangeLimit);
}

namespace
{

// A media file of the plan: published from the scrape (a cache file or a file used in place) or composed by the export (a mix picture, the size an estimate).
ExportRunPlanItem MediaItem(const std::string& path, ExportAction action, ExportOriginKind kind, std::uint64_t size, const std::string& game)
{
    ExportRunPlanItem item = Owned(path, action, ExportFileRole::Media, "snes", game, size);
    item.origin.kind = kind;
    item.sizeEstimated = kind == ExportOriginKind::Composed;
    if (kind == ExportOriginKind::Composed && action == ExportAction::Replace)
        item.reason = "the mix or its pictures changed";
    return item;
}

// PlanOf, with what the planner adds for composed pictures.
ExportRunPlan MediaPlan(std::vector<ExportRunPlanItem> items)
{
    ExportRunPlan plan = PlanOf(items);
    for (const ExportRunPlanItem& item : plan.items)
    {
        if ((item.action == ExportAction::Add || item.action == ExportAction::Replace) && item.origin.kind == ExportOriginKind::Composed)
        {
            ++plan.composedToCopy;
            plan.bytesEstimated += item.size;
        }
    }
    return plan;
}

} // namespace

TEST_CASE("published and composed media: the summary line counts both and sizes that include an estimate say 'about'")
{
    const ExportRunPlan plan = MediaPlan({MediaItem("roms/snes/media/box/A.png", ExportAction::Add, ExportOriginKind::CacheFile, 2048, "A"),
                                          MediaItem("roms/snes/media/marquee/A.png", ExportAction::Add, ExportOriginKind::PlaceFile, 4096, "A"),
                                          MediaItem("roms/snes/media/mix/A.png", ExportAction::Add, ExportOriginKind::Composed, 1024 * 1024, "A"),
                                          Owned("roms/snes/A.sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "A", 4096)});
    REQUIRE(plan.composedToCopy == 1);
    CHECK(plan.PublishedToCopy() == 2);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(HasLine(report, "Published media: 2 file(s) from the scrape, 1 mix picture(s) composed by the export"));
    CHECK(HasLine(report, "Media: add 3 (about 1.0 MB)"));
    CHECK(HasLine(report, "ROMs and ROM sets: add 1 (4.0 KB)"));
    CHECK(HasLine(report, "To write: about 1.0 MB"));
    CHECK(plan.SummaryText().find("add 4 file(s) (about 1.0 MB)") != std::string::npos);

    // the free-space warning says it too
    const ExportPlanReport tight = ExportPlanReport::Build(plan, 1024);
    CHECK(tight.doesNotFit);
    CHECK(HasLine(tight, "WARNING: the files to write (about 1.0 MB) do not fit"));

    // nothing estimated: no "about", and no line about published media for a plan with none
    const ExportRunPlan plain = MediaPlan({Owned("roms/snes/media/x.png", ExportAction::Add, ExportFileRole::Media, "snes", "X", 4096)});
    const ExportPlanReport plainReport = ExportPlanReport::Build(plain, std::nullopt);
    CHECK_FALSE(HasLine(plainReport, "about"));
    CHECK_FALSE(HasLine(plainReport, "Published media"));
    CHECK(plain.SummaryText().find("about") == std::string::npos);

    // only one of the two
    const ExportRunPlan onlyScraped = MediaPlan({MediaItem("roms/snes/media/box/A.png", ExportAction::Add, ExportOriginKind::CacheFile, 2048, "A")});
    CHECK(HasLine(ExportPlanReport::Build(onlyScraped, std::nullopt), "Published media: 1 file(s) from the scrape"));
    CHECK_FALSE(HasLine(ExportPlanReport::Build(onlyScraped, std::nullopt), "composed by the export"));
    const ExportRunPlan onlyComposed = MediaPlan({MediaItem("roms/snes/media/mix/A.png", ExportAction::Add, ExportOriginKind::Composed, 2048, "A")});
    CHECK(HasLine(ExportPlanReport::Build(onlyComposed, std::nullopt), "Published media: 1 mix picture(s) composed by the export"));
}

TEST_CASE("the row of a composed picture says it is a mix picture and its size is an estimate; a replaced one gives the reason")
{
    const ExportRunPlan plan = MediaPlan({MediaItem("roms/snes/media/mix/A.png", ExportAction::Add, ExportOriginKind::Composed, 1363149, "A"),
                                          MediaItem("roms/snes/media/mix/B.png", ExportAction::Replace, ExportOriginKind::Composed, 1363149, "B"),
                                          MediaItem("roms/snes/media/box/A.png", ExportAction::Add, ExportOriginKind::CacheFile, 2048, "A")});
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    bool added = false;
    bool replaced = false;
    bool scraped = false;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.path == "roms/snes/media/mix/A.png")
        {
            added = true;
            CHECK(row.kind == "mix picture");
            CHECK(row.detail == "composed from the mix");
            CHECK(row.sizeEstimated);
        }
        else if (row.path == "roms/snes/media/mix/B.png")
        {
            replaced = true;
            CHECK(row.action == ExportPlanRowAction::Replace);
            CHECK(row.kind == "mix picture");
            CHECK(row.detail == "the mix or its pictures changed");
            CHECK(row.sizeEstimated);
        }
        else
        {
            scraped = true;
            CHECK(row.kind == "media");
            CHECK_FALSE(row.sizeEstimated);
        }
    }
    CHECK(added);
    CHECK(replaced);
    CHECK(scraped);
    CHECK(ExportRunPlan::SizeText(1363149, true) == "about 1.3 MB");
    CHECK(ExportRunPlan::SizeText(1363149, false) == "1.3 MB");
}

TEST_CASE("many additions: the media total counts the composed pictures and the estimate; the ROM rows do not")
{
    std::vector<ExportRunPlanItem> items;
    for (int i = 0; i < 20; ++i)
    {
        items.push_back(MediaItem("roms/snes/media/box/g" + std::to_string(100 + i) + ".png", ExportAction::Add, ExportOriginKind::CacheFile, 100, "G" + std::to_string(i)));
        items.push_back(MediaItem("roms/snes/media/mix/g" + std::to_string(100 + i) + ".png", ExportAction::Add, ExportOriginKind::Composed, 5000, "G" + std::to_string(i)));
        items.push_back(Owned("roms/snes/g" + std::to_string(100 + i) + ".sfc", ExportAction::Add, ExportFileRole::Rom, "snes", "G" + std::to_string(i), 10));
    }
    const ExportRunPlan plan = MediaPlan(items);
    const ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    REQUIRE(report.addsSummarized);
    const ExportPlanRow* media = nullptr;
    const ExportPlanRow* roms = nullptr;
    for (const ExportPlanRow& row : report.rows)
    {
        if (row.kind == "media")
            media = &row;
        else if (row.kind == "ROMs")
            roms = &row;
    }
    REQUIRE(media != nullptr);
    REQUIRE(roms != nullptr);
    CHECK(media->count == 40);
    CHECK(media->composed == 20);
    CHECK(media->sizeEstimated);
    CHECK(media->detail.find("20 of them are mix pictures composed by the export") != std::string::npos);
    CHECK(roms->count == 20);
    CHECK(roms->composed == 0);
    CHECK_FALSE(roms->sizeEstimated);
    CHECK(roms->detail.find("mix picture") == std::string::npos);
    CHECK(report.addCount == 60);
}

TEST_CASE("notes about games without a layout come last and never count; a duplicate output tag is serious and makes Cancel the default")
{
    ExportRunPlan plan = MediaPlan({MediaItem("roms/snes/media/mix/A.png", ExportAction::Add, ExportOriginKind::Composed, 2048, "A")});
    ExportProblem note;
    note.kind = ExportProblemKind::Note;
    note.system = "snes";
    note.message = "1 game(s) have no complete layout for Marquee; nothing is published for them";
    plan.problems.push_back(note);
    ExportPlanReport report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.noteCount == 1);
    CHECK(report.ProblemCount() == 0);
    CHECK_FALSE(report.hasSeriousProblems);
    CHECK_FALSE(report.CancelIsDefault());
    REQUIRE(report.rows.size() == 2);
    CHECK(report.rows.back().action == ExportPlanRowAction::Note);
    CHECK(report.rows.back().detail.find("no complete layout for Marquee") != std::string::npos);

    ExportProblem duplicate;
    duplicate.kind = ExportProblemKind::DuplicateDestination;
    duplicate.system = "snes";
    duplicate.message = "'Box' and 'Marquee' have the same output tag 'marquee'; 'Box' (the first) publishes to it";
    plan.problems.push_back(duplicate);
    report = ExportPlanReport::Build(plan, std::nullopt);
    CHECK(report.problemCount == 1);
    CHECK(report.noteCount == 1);
    CHECK(report.hasSeriousProblems);
    CHECK(report.CancelIsDefault());
    CHECK(report.rows.back().action == ExportPlanRowAction::Note);
}
