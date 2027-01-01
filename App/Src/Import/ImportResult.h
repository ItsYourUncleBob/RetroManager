#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Import/ImportApplyResult.h"
#include "Import/ImportCommandKind.h"
#include "Import/ImportPlan.h"

namespace RetroManager
{

// What an import command did: counts of the plan and of what was applied, the problems found, the times.
struct ImportResult
{
    ImportCommandKind kind = ImportCommandKind::ImportData;
    // The command was cancelled: the project is exactly as it was.
    bool cancelled = false;
    // The command could not run at all (see `error`).
    bool failed = false;
    std::string error;

    // The plan's size and counts.
    std::size_t plannedCreates = 0;
    std::size_t plannedUpdates = 0;
    std::size_t plannedExcludes = 0;
    std::size_t matched = 0;
    std::size_t relinked = 0;
    std::size_t skippedEntries = 0;
    std::size_t lowerPriorityEntries = 0;
    // Additional files not imported and unsure games imported, per reason.
    std::vector<GameFileTally> fileTallies;
    std::size_t idsSet = 0;
    std::size_t idsUnmatched = 0;
    std::size_t gamesLooked = 0;
    ImportApplyResult applied;
    std::vector<std::string> notes;
    std::vector<ImportProblem> problems;

    double readSeconds = 0.0;
    double planSeconds = 0.0;
    double applySeconds = 0.0;

    // Takes the counts of a plan (not its lists).
    void TakePlan(const ImportPlan& plan);
    // The text for the output log: the counts in a sentence, then the notes.
    [[nodiscard]] std::string SummaryText() const;
    // True when the project was changed (something was applied).
    [[nodiscard]] bool ChangedProject() const { return applied.created + applied.updated + applied.excluded != 0; }
};

} // namespace RetroManager
