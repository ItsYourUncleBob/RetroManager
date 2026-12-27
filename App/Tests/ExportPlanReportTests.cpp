// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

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
    REQUIRE(report.problems.size() == 2);
    CHECK(report.problems[0].kind == "note");
    CHECK(report.problems[1].kind == "not in a source");
    CHECK(report.problems[1].where == "snes: roms/snes/media/y.png");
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
    CHECK(report.problems[2].kind == "file in the way");
}

TEST_CASE("the free space of an existing folder can be asked, a missing one gives nothing")
{
    CHECK(ExportPlanReport::FreeSpaceAt(std::filesystem::temp_directory_path()).has_value());
    CHECK_FALSE(ExportPlanReport::FreeSpaceAt(std::filesystem::temp_directory_path() / "no_such_folder_for_the_test").has_value());
}
