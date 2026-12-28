#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Export/ExportPlanRow.h"
#include "Export/ExportProblem.h"
#include "Export/ExportRunPlan.h"

namespace RetroManager
{

// What the plan dialog shows of an ExportRunPlan: the lines of text, the files and problems as rows, the free space, and the two facts that decide
// which button is the default (the plan removes files; the plan has problems that matter). UI-free so that it is tested without a window.
struct ExportPlanReport
{
    // "Export Data to 'Staging folder'".
    std::string title;
    // The summary lines in the order they are shown ("Destination: ...", "Folder: ...", "ROMs and ROM sets: add 12 (3.2 GB), ...").
    std::vector<std::string> lines;
    // More file additions than this are not listed one by one: a row per system (ROMs), one for the media and one for the BIOS files give
    // their totals instead. Additions matter less to a user than changes to what is already installed.
    static constexpr std::size_t MaxListedAdds = 25;
    // The most removals, replacements, conflicts and problems shown as rows; the rest is counted, and written to the Output panel.
    static constexpr std::size_t DefaultChangeLimit = 2000;
    // The rows of the table, in the order shown: removals, replacements, files in the way, problems, additions, notes; within a group by
    // system, game and path. Files that are kept are not rows.
    std::vector<ExportPlanRow> rows;
    // Rows left out of `rows` because there were more than the limit (the end of the removals, replacements, conflicts and problems).
    std::vector<ExportPlanRow> hiddenRows;
    // How many files (or problems, or notes) there are of each action, shown or not: a summary row counts all the files it stands for, a game
    // list is one.
    std::size_t removeCount = 0;
    std::size_t replaceCount = 0;
    std::size_t conflictCount = 0;
    std::size_t problemCount = 0;
    std::size_t addCount = 0;
    std::size_t noteCount = 0;
    // The additions are shown as totals.
    bool addsSummarized = false;
    // The plan has nothing to write or delete.
    bool nothingToDo = false;
    bool removesFiles = false;
    // At least one problem is serious (a source that cannot be read, a file in the way, a game list that cannot be used, ...); a note or a
    // file missing in the sources is not.
    bool hasSeriousProblems = false;
    // Bytes the copies write and the free space of the destination's drive (when known).
    std::uint64_t bytesToWrite = 0;
    std::optional<std::uint64_t> freeBytes;
    // True when the files do not fit.
    bool doesNotFit = false;

    // Problems and files in the way (real problems; notes are not counted).
    [[nodiscard]] std::size_t ProblemCount() const { return conflictCount + problemCount; }
    // "Problems and files in the way (2)", or "No problems"; with notes "; 1 note(s) at the end of the list" is added.
    [[nodiscard]] std::string ProblemsHeadline() const;
    // "and 12 more rows are not listed here; they are in the Output panel"; empty when every row is shown.
    [[nodiscard]] std::string HiddenRowsText() const;
    // One line per hidden row, for the Output panel.
    [[nodiscard]] std::vector<std::string> HiddenRowLines() const;
    // The kind of a row for a mix picture that the export composes.
    static constexpr const char* MixPictureKind = "mix picture";
    // "ROM", "media", ...
    [[nodiscard]] static std::string RoleName(ExportFileRole role);

    // Cancel (not Export) is the default button of the dialog.
    [[nodiscard]] bool CancelIsDefault() const { return removesFiles || hasSeriousProblems || doesNotFit; }

    // `freeBytes` is the free space at the destination, when it could be asked.
    [[nodiscard]] static ExportPlanReport Build(const ExportRunPlan& plan, std::optional<std::uint64_t> freeBytes, std::size_t changeLimit = DefaultChangeLimit);
    // The free space on the volume of `folder`, nothing when it cannot be asked.
    [[nodiscard]] static std::optional<std::uint64_t> FreeSpaceAt(const std::filesystem::path& folder);
    // "source unavailable", "file in the way", ...
    [[nodiscard]] static std::string KindName(ExportProblemKind kind);
    // True for a problem the user should look at before exporting.
    [[nodiscard]] static bool IsSerious(const ExportProblem& problem);
};

} // namespace RetroManager
