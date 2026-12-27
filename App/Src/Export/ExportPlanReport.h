#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Export/ExportProblem.h"
#include "Export/ExportRunPlan.h"

namespace RetroManager
{

// What the plan dialog shows of an ExportRunPlan: the lines of text, the problems as rows, the free space, and the two facts that decide
// which button is the default (the plan removes files; the plan has problems that matter). UI-free so that it is tested without a window.
struct ExportPlanReport
{
    // "Export Data to 'Staging folder'".
    std::string title;
    // The summary lines in the order they are shown ("Destination: ...", "Folder: ...", "ROMs and ROM sets: add 12 (3.2 GB), ...").
    std::vector<std::string> lines;
    // One row per problem: kind, where, message.
    struct ProblemRow
    {
        std::string kind;
        std::string where;
        std::string message;
        bool serious = false;
    };
    std::vector<ProblemRow> problems;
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

    // Cancel (not Export) is the default button of the dialog.
    [[nodiscard]] bool CancelIsDefault() const { return removesFiles || hasSeriousProblems || doesNotFit; }

    // `freeBytes` is the free space at the destination, when it could be asked.
    [[nodiscard]] static ExportPlanReport Build(const ExportRunPlan& plan, std::optional<std::uint64_t> freeBytes);
    // The free space on the volume of `folder`, nothing when it cannot be asked.
    [[nodiscard]] static std::optional<std::uint64_t> FreeSpaceAt(const std::filesystem::path& folder);
    // "source unavailable", "file in the way", ...
    [[nodiscard]] static std::string KindName(ExportProblemKind kind);
    // True for a problem the user should look at before exporting.
    [[nodiscard]] static bool IsSerious(const ExportProblem& problem);
};

} // namespace RetroManager
